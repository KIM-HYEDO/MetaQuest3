"""Receive Unity UDP or Quest WebRTC poses and stream them to a local monitor."""
import argparse
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
from pathlib import Path
import asyncio
import struct
from threading import Lock, Thread
import time
import sys
import socket

ROOT = Path(__file__).resolve().parent
parts = ('left', 'right', 'head')
bridge = None
lock = Lock()
history = deque(maxlen=1024)
xr = dict(state=None, stamp=0, at=0)
errors = (ValueError, TypeError, KeyError, AttributeError, OverflowError, RecursionError)


WIRE = {b'QPS1': struct.Struct('<4sIQQdd14f'), b'QPS2': struct.Struct('<4sIQQdd21f'),
        b'QPS3': struct.Struct('<4sIQQdd21f4fII4fII')}


def decode_controls(block, hand):
    x, y, trigger, squeeze, down, active = block
    if (active & ~0xfff or down & ~0x1ff or down & ~active or
            (hand == 'right' and active & 8) or
            not (-1 <= x <= 1 and -1 <= y <= 1 and 0 <= trigger <= 1 and 0 <= squeeze <= 1)):
        raise ValueError('Invalid controller input')
    if not active:
        return None
    first, second = ('x', 'y') if hand == 'left' else ('a', 'b')
    names = (first, second, 'stick_click', 'menu', first+'_touch', second+'_touch',
             'stick_touch', 'trigger_touch', 'thumbrest_touch')
    buttons = {name: int(bool(down & (1 << i))) if active & (1 << i) else None
               for i, name in enumerate(names)}
    axes = [x if active & 512 else None, y if active & 512 else None,
            trigger if active & 1024 else None, squeeze if active & 2048 else None]
    for key, value in zip(('trigger_pressed', 'grip_pressed'), axes[2:]):
        buttons[key] = None if value is None else int(value >= 0.5)
    return dict(stick_x=axes[0], stick_y=axes[1], trigger=axes[2], grip=axes[3], buttons=buttons)



class PoseInput:
    def __init__(self, source):
        self.source = source
        self.session = None
        self.retired = deque(maxlen=64)
        self.seq = self.gaps = 0

    def push(self, data):
        wire = WIRE.get(data[:4]) if isinstance(data, bytes) else None
        if not wire or len(data) != wire.size:
            return False
        magic, flags, session, seq, t, stamp, *values = wire.unpack(data)
        if flags > (3 if magic == b'QPS1' else 7) or not seq or session in self.retired:
            return False
        if not all(math.isfinite(x) for x in (t, stamp, *values)) or max(map(abs, values)) >= 10000:
            return False
        controls = {}
        if magic == b'QPS3':
            try:
                controls = {'left': decode_controls(values[21:27], 'left'),
                            'right': decode_controls(values[27:33], 'right')}
            except ValueError:
                return False
        if session != self.session:
            if self.session is not None:
                self.retired.append(self.session)
            self.session, self.seq, self.gaps = session, 0, 0
        if seq <= self.seq:
            return False
        if self.seq:
            self.gaps += seq - self.seq - 1
        self.seq = seq
        p = dict(source=self.source, seq=seq, session=str(session), gaps=self.gaps, t=t,
                 left=values[:7] if flags & 1 else None, right=values[7:14] if flags & 2 else None,
                 head=values[14:21] if flags & 4 else None)
        if controls:
            p['controls'] = controls
        with lock:
            if self.source == 'WebXR':
                if stamp <= xr['stamp']:
                    return False
                xr.update(state=None, stamp=stamp)
            if history and (history[-1]['source'], history[-1]['session']) != (self.source, p['session']):
                history.clear()
            p['id'] = seq
            history.append(dict(p, at=time.monotonic()))
        if bridge is not None:
            bridge.submit(p)
        if not args.quiet:
            print(json.dumps(p), flush=True)
        return True


def handle_datagram(sock, poses, packet, address, discovery=True):
    if len(packet) == 16 and packet.startswith(b'QPSFIND1'):
        if discovery:
            try:
                sock.sendto(b'QPSOFFER' + packet[8:], address)
            except OSError:
                # A disappearing peer must not terminate the pose receiver.
                pass
        return
    poses.push(packet)


def udp_loop(sock, discovery=True):
    poses = PoseInput('Unity')
    while True:
        packet, address = sock.recvfrom(WIRE[b'QPS3'].size + 1)
        handle_datagram(sock, poses, packet, address, discovery)


async def answer(offer):
    pc = RTCPeerConnection(RTCConfiguration(iceServers=[]))
    poses = PoseInput('WebXR')
    last = time.monotonic()

    @pc.on('datachannel')
    def opened(channel):
        if channel.label != 'pose':
            channel.close()
            return

        @channel.on('message')
        def message(data):
            nonlocal last
            if poses.push(data):
                last = time.monotonic()
                if channel.readyState == 'open' and not channel.bufferedAmount:
                    channel.send('ok')

    async def expire():
        try:
            while pc.connectionState not in ('closed', 'failed') and time.monotonic() - last < 15:
                await asyncio.sleep(2)
        finally:
            await pc.close()

    try:
        await pc.setRemoteDescription(RTCSessionDescription(sdp=offer['sdp'], type='offer'))
        await pc.setLocalDescription(await pc.createAnswer())
        desc = pc.localDescription
        task = asyncio.create_task(expire())
        tasks.add(task)
        task.add_done_callback(tasks.discard)
        return json.dumps(dict(type=desc.type, sdp=desc.sdp)).encode()
    except BaseException:
        await pc.close()
        raise


class Page(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path == '/events' and self.page == 'dashboard.html':
            self.events()
            return
        if self.path.split('?')[0] != '/':
            return self.send_error(404)
        body = (ROOT / self.page).read_bytes()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def events(self):
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        last = None
        try:
            while True:
                with lock:
                    now = time.monotonic()
                    latest = history[-1] if history else None
                    age = now - latest['at'] if latest else None
                    state = xr['state'] if not latest or latest['source'] == 'WebXR' else None
                    if state == 'resuming' and now - xr['at'] > 3:
                        state = None
                    recent = [p for p in reversed(history) if now - p['at'] < 1]
                if latest is not last or not recent or state:
                    # All arrival timestamps are from the same monotonic PC clock.
                    window = []
                    for item in recent:
                        window.append(item)
                        if recent[0]['at'] - item['at'] >= .5:
                            break
                    dt = window[0]['at'] - window[-1]['at'] if window else 0
                    rates = None
                    if dt >= .1:
                        rates = [(len(window)-1)/dt] + [
                            sum(item[k] is not None for item in window[:-1])/dt for k in parts]
                    data = dict(frame=latest, state=state, age=age, hz=len(recent), rates=rates,
                                valid=[sum(p[h] is not None for p in recent) for h in parts])
                    self.wfile.write(('data: ' + json.dumps(data) + '\n\n').encode())
                    last = latest
                time.sleep(1/60 if recent else .25)
        except ConnectionError:
            pass


class Quest(Page):
    page = 'quest.html'

    def do_POST(self):
        if self.path not in ('/offer', '/state') or self.headers.get_content_type() != 'application/json':
            return self.send_error(400)
        try:
            length = int(self.headers['Content-Length'])
            if not 0 < length <= 65536:
                return self.send_error(413)
            batch = json.loads(self.rfile.read(length))
            if self.path == '/state':
                state, stamp = batch['state'], batch['stamp']
                if state not in ('paused', 'ended', 'resuming', 'error') or not math.isfinite(stamp):
                    raise ValueError
                with lock:
                    if stamp > xr['stamp']:
                        xr.update(state=state, stamp=stamp, at=time.monotonic())
                self.send_response(204)
                self.end_headers()
                return
            if batch['type'] != 'offer' or not isinstance(batch['sdp'], str):
                raise ValueError
            future = asyncio.run_coroutine_threadsafe(answer(batch), loop)
            try:
                body = future.result(timeout=5)
            except Exception as exc:
                future.cancel()
                print('WebRTC negotiation:', exc, file=sys.stderr)
                return self.send_error(400)
        except errors:
            return self.send_error(400)
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class Monitor(Page):
    page = 'dashboard.html'


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--quiet', action='store_true', help='Hide JSON output')
    parser.add_argument('--udp-only', action='store_true', help='Direct UDP only (native or Unity)')
    parser.add_argument('--ros2', action='store_true', help='Publish tracked poses to ROS 2')
    parser.add_argument('--no-discovery', action='store_true', help='Ignore discovery probes and accept direct packets only')
    args = parser.parse_args()
    with ThreadingHTTPServer(('127.0.0.1', 8765), Monitor) as dashboard, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(('', 17000))
        if not args.udp_only:
            sys.path.insert(0, str(ROOT / '.rtc'))
            from aiortc import RTCPeerConnection, RTCConfiguration, RTCSessionDescription
            tasks = set()
            loop = asyncio.new_event_loop()
            web = ThreadingHTTPServer(('', 8000), Quest)
            Thread(target=loop.run_forever, daemon=True).start()
            Thread(target=web.serve_forever, daemon=True).start()
            print('Quest WebRTC / UDP  http://192.168.0.106:8000/')
        if args.ros2:
            try:
                from ros2_bridge import PoseBridge
                bridge = PoseBridge()
            except ImportError as exc:
                parser.error(f'{exc}. Source ROS 2 with rclpy, geometry_msgs and sensor_msgs or omit --ros2.')
            print('ROS 2: /quest/{left,right,head}/pose (quest_world), /quest/{left,right}/joy', flush=True)
        Thread(target=udp_loop, args=(udp, not args.no_discovery), daemon=True).start()
        mode = 'off' if args.no_discovery else 'on'
        print(f'UDP 17000  |  Discovery {mode}  |  PC  http://127.0.0.1:8765/', flush=True)
        try:
            dashboard.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            if bridge is not None:
                bridge.close()
