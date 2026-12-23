using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using UnityEngine;
using UnityEngine.XR;

public sealed class QuestPoseStreamer : MonoBehaviour
{
    [SerializeField] private string pcAddress = "192.168.0.106";
    [SerializeField] private int pcPort = 17000;
    private readonly byte[] packet = new byte[96];
    private BinaryWriter writer;
    private Socket sender;
    private IPEndPoint target;
    private ulong sequence;
    private ulong session;
    private float nextWarning;

    private void Start()
    {
        Application.targetFrameRate = 120;
        Screen.sleepTimeout = SleepTimeout.NeverSleep;
        target = new IPEndPoint(IPAddress.Parse(pcAddress), pcPort);
        sender = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
        sender.Blocking = false;
        writer = new BinaryWriter(new MemoryStream(packet));
        session = BitConverter.ToUInt64(Guid.NewGuid().ToByteArray(), 0);
    }

    private bool WriteHand(XRNode node)
    {
        var d = InputDevices.GetDeviceAtXRNode(node);
        if (d.isValid && d.TryGetFeatureValue(CommonUsages.isTracked, out bool tracked) && tracked &&
            d.TryGetFeatureValue(CommonUsages.devicePosition, out Vector3 p) &&
            d.TryGetFeatureValue(CommonUsages.deviceRotation, out Quaternion q))
        {
            writer.Write(p.x); writer.Write(p.y); writer.Write(p.z);
            writer.Write(q.x); writer.Write(q.y); writer.Write(q.z); writer.Write(q.w);
            return true;
        }
        for (int i = 0; i < 7; i++) writer.Write(0f);
        return false;
    }

    private void Update()
    {
        writer.BaseStream.Position = 0;
        writer.Write(0x31535051u); // QPS1, little endian
        writer.Write(0u);
        writer.Write(session);
        writer.Write(++sequence);
        writer.Write(Time.realtimeSinceStartupAsDouble);
        writer.Write(0.0); // WebXR lifecycle timestamp, unused in Unity
        uint flags = WriteHand(XRNode.LeftHand) ? 1u : 0u;
        if (WriteHand(XRNode.RightHand)) flags |= 2u;
        packet[4] = (byte)flags;
        try
        {
            sender.SendTo(packet, target);
        }
        catch (SocketException e)
        {
            // Never queue an old pose for retransmission.
            if (Time.unscaledTime >= nextWarning)
            {
                Debug.LogWarning("Pose UDP: " + e.SocketErrorCode);
                nextWarning = Time.unscaledTime + 3;
            }
        }
    }

    private void OnDestroy()
    {
        sender?.Dispose();
        writer?.Dispose();
    }
}
