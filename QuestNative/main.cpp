#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <android_native_app_glue.h>
#include <android/log.h>
#include <android/window.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <deque>
#include <vector>
#include <cstring>
#include <cstdio>
#include <stdexcept>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"QuestPose",__VA_ARGS__)
#define XR(call) do { XrResult rc=(call); if(XR_FAILED(rc)){ LOG("%s failed %d",#call,rc); throw std::runtime_error(#call); } }while(0)
#ifndef DEST_IP
#define DEST_IP "192.168.0.106"
#endif

struct Controls {
    float stickX,stickY,trigger,squeeze;
    uint32_t pressed,available;
};
struct Packet {
    char magic[4]={'Q','P','S','3'};
    uint32_t flags=0;
    uint64_t session=0, seq=0;
    double time=0, reserved=0;
    float hand[3][7]{};
    Controls controls[2]{};
};
// Exclude the ARM64 alignment padding after the final input mask.
constexpr size_t wireSize=offsetof(Packet,controls)+sizeof(Packet::controls);
static_assert(wireSize==172 && offsetof(Packet,controls)==124 && offsetof(Packet,hand)==40);
#include "panel.h"

using Clock=std::chrono::steady_clock;
struct App {
    android_app* app;
    XrInstance instance{};
    XrSystemId system{};
    XrSession session{};
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    XrSpace base{},viewer{},grips[2]{};
    XrActionSet actions{};
    XrAction grip{},inputs[12]{};
    double exitSince=-1;
    XrPath hands[2]{};
    bool running=false,quit=false,refresh=false;
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLContext context=EGL_NO_CONTEXT;
    EGLSurface surface=EGL_NO_SURFACE;
    int sock=-1;
    sockaddr_in target{};
    Panel panel;
    Packet packet;
    Clock::time_point start=Clock::now();
    struct Sample { double at; bool sent; uint32_t flags; };
    std::deque<Sample> samples;
    double txHz=-1,leftHz=-1,rightHz=-1,headHz=-1;
    bool sent=false;

    template<class T> T function(const char *name){
        PFN_xrVoidFunction f=nullptr;
        XR(xrGetInstanceProcAddr(instance,name,&f));
        return reinterpret_cast<T>(f);
    }
    XrPath path(const char* s){
        XrPath p;
        XR(xrStringToPath(instance,s,&p));
        return p;
    }
    void init(){
        auto activity=app->activity;
        XrLoaderInitInfoAndroidKHR init{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        init.applicationVM=activity->vm;
        init.applicationContext=activity->clazz;
        XR(function<PFN_xrInitializeLoaderKHR>("xrInitializeLoaderKHR")(
            reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR*>(&init)));
        uint32_t n=0;
        XR(xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr));
        std::vector<XrExtensionProperties> ex(n,{XR_TYPE_EXTENSION_PROPERTIES});
        XR(xrEnumerateInstanceExtensionProperties(nullptr,n,&n,ex.data()));
        for(auto &e:ex) if(!strcmp(e.extensionName,XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME))refresh=true;
        const char* names[]={XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
            XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME};
        XrInstanceCreateInfoAndroidKHR android{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
        android.applicationVM=activity->vm;
        android.applicationActivity=activity->clazz;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        ci.next=&android;
        strcpy(ci.applicationInfo.applicationName,"Quest Pose UDP");
        ci.applicationInfo.applicationVersion=1;
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,34);
        ci.enabledExtensionCount=refresh?3:2;
        ci.enabledExtensionNames=names;
        XR(xrCreateInstance(&ci,&instance));
        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};
        si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XR(xrGetSystem(instance,&si,&system));
        graphics();
        setupActions();
        XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        ri.poseInReferenceSpace.orientation.w=1;
        ri.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
        XR(xrCreateReferenceSpace(session,&ri,&viewer));
        ri.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
        XR(xrCreateReferenceSpace(session,&ri,&base));
        panel.init(session,viewer);
        sock=socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK,0);
        target.sin_family=AF_INET;
        target.sin_port=htons(17000);
        if(sock<0 || inet_pton(AF_INET,DEST_IP,&target.sin_addr)!=1)
            throw std::runtime_error("UDP setup");
        arc4random_buf(&packet.session,sizeof(packet.session));
        start=Clock::now();
    }
    void graphics(){
        XrGraphicsRequirementsOpenGLESKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
        XR(function<PFN_xrGetOpenGLESGraphicsRequirementsKHR>("xrGetOpenGLESGraphicsRequirementsKHR")(instance,system,&req));
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        EGLConfig config{};
        EGLint count=0;
        const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
        if(!eglInitialize(display,nullptr,nullptr)||!eglChooseConfig(display,attrs,&config,1,&count)||!count)
            throw std::runtime_error("EGL config");
        const EGLint version[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);
        const EGLint size[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};
        surface=eglCreatePbufferSurface(display,config,size);
        if(!eglMakeCurrent(display,surface,surface,context))throw std::runtime_error("EGL current");
        XrGraphicsBindingOpenGLESAndroidKHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
        binding.display=display; binding.config=config; binding.context=context;
        XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO};
        sc.systemId=system; sc.next=&binding;
        XR(xrCreateSession(instance,&sc,&session));
    }
    void setupActions(){
        XrActionSetCreateInfo ai{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy(ai.actionSetName,"controls");
        strcpy(ai.localizedActionSetName,"Controls");
        XR(xrCreateActionSet(instance,&ai,&actions));
        hands[0]=path("/user/hand/left"); hands[1]=path("/user/hand/right");
        XrActionCreateInfo ac{XR_TYPE_ACTION_CREATE_INFO};
        ac.actionType=XR_ACTION_TYPE_POSE_INPUT;
        ac.countSubactionPaths=2; ac.subactionPaths=hands;
        strcpy(ac.actionName,"grip"); strcpy(ac.localizedActionName,"Grip");
        XR(xrCreateAction(actions,&ac,&grip));
        std::vector<XrActionSuggestedBinding> buttons;
        const char* names[]={"primary","secondary","stick_click","menu","primary_touch",
            "secondary_touch","stick_touch","trigger_touch","rest_touch","stick","trigger","squeeze"};
        const char* left[]={"x/click","y/click","thumbstick/click","menu/click","x/touch",
            "y/touch","thumbstick/touch","trigger/touch","thumbrest/touch","thumbstick","trigger/value","squeeze/value"};
        const char* right[]={"a/click","b/click","thumbstick/click",nullptr,"a/touch",
            "b/touch","thumbstick/touch","trigger/touch","thumbrest/touch","thumbstick","trigger/value","squeeze/value"};
        for(int i=0;i<2;i++)
            buttons.push_back({grip,path(i?"/user/hand/right/input/grip/pose":"/user/hand/left/input/grip/pose")});
        for(int k=0;k<12;k++){
            ac.actionType=k<9?XR_ACTION_TYPE_BOOLEAN_INPUT:k==9?XR_ACTION_TYPE_VECTOR2F_INPUT:XR_ACTION_TYPE_FLOAT_INPUT;
            ac.countSubactionPaths=right[k]?2:1;
            strcpy(ac.actionName,names[k]); strcpy(ac.localizedActionName,names[k]);
            XR(xrCreateAction(actions,&ac,&inputs[k]));
            for(unsigned i=0;i<ac.countSubactionPaths;i++){
                char key[128];
                snprintf(key,sizeof(key),"/user/hand/%s/input/%s",i?"right":"left",i?right[k]:left[k]);
                buttons.push_back({inputs[k],path(key)});
            }
        }
        XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        profile.interactionProfile=path("/interaction_profiles/oculus/touch_controller");
        profile.suggestedBindings=buttons.data(); profile.countSuggestedBindings=buttons.size();
        XR(xrSuggestInteractionProfileBindings(instance,&profile));
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets=1; attach.actionSets=&actions;
        XR(xrAttachSessionActionSets(session,&attach));
        for(int i=0;i<2;i++){
            XrActionSpaceCreateInfo space{XR_TYPE_ACTION_SPACE_CREATE_INFO};
            space.action=grip; space.subactionPath=hands[i]; space.poseInActionSpace.orientation.w=1;
            XR(xrCreateActionSpace(session,&space,&grips[i]));
        }
    }
    void requestRate(){
        if(!refresh)return;
        auto list=function<PFN_xrEnumerateDisplayRefreshRatesFB>("xrEnumerateDisplayRefreshRatesFB");
        uint32_t n=0;
        if(XR_FAILED(list(session,0,&n,nullptr)))return;
        std::vector<float> rates(n);
        if(XR_FAILED(list(session,n,&n,rates.data())))return;
        float best=0;
        for(float rate:rates)if(rate<=120 && rate>best)best=rate;
        if(best>0){
            auto result=function<PFN_xrRequestDisplayRefreshRateFB>("xrRequestDisplayRefreshRateFB")(session,best);
            LOG("Request %.1f Hz: %d",best,result);
        }
    }
    void events(){
        XrEventDataBuffer buf{XR_TYPE_EVENT_DATA_BUFFER};
        while(xrPollEvent(instance,&buf)==XR_SUCCESS){
            if(buf.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)quit=true;
            if(buf.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){
                state=reinterpret_cast<XrEventDataSessionStateChanged*>(&buf)->state;
                LOG("Session state %d",state);
                if(state==XR_SESSION_STATE_READY){
                    XrSessionBeginInfo info{XR_TYPE_SESSION_BEGIN_INFO};
                    info.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    XR(xrBeginSession(session,&info));
                    running=true;
                }else if(state==XR_SESSION_STATE_FOCUSED){
                    exitSince=-1;
                    requestRate();
                    samples.clear(); txHz=leftHz=rightHz=headHz=-1; panel.next=0;
                }else if(state==XR_SESSION_STATE_STOPPING){
                    XR(xrEndSession(session));
                    running=false;
                }else if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)quit=true;
            }
            buf={XR_TYPE_EVENT_DATA_BUFFER};
        }
    }
    double elapsed(){return std::chrono::duration<double>(Clock::now()-start).count();}
    void sample(XrTime predicted){
        XrActiveActionSet active{actions,XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
        sync.countActiveActionSets=1; sync.activeActionSets=&active;
        auto result=xrSyncActions(session,&sync);
        if(result!=XR_SUCCESS)return;
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        // Input validity is independent of optical grip tracking.
        for(int i=0;i<2;i++){
            Controls& c=packet.controls[i];
            c={};
            gi.subactionPath=hands[i];
            for(int k=0;k<12;k++){
                if(i==1 && k==3)continue;
                gi.action=inputs[k];
                if(k<9){
                    XrActionStateBoolean v{XR_TYPE_ACTION_STATE_BOOLEAN};
                    if(xrGetActionStateBoolean(session,&gi,&v)!=XR_SUCCESS || !v.isActive)continue;
                    if(v.currentState)c.pressed|=1u<<k;
                }else if(k==9){
                    XrActionStateVector2f v{XR_TYPE_ACTION_STATE_VECTOR2F};
                    if(xrGetActionStateVector2f(session,&gi,&v)!=XR_SUCCESS || !v.isActive)continue;
                    c.stickX=v.currentState.x; c.stickY=v.currentState.y;
                }else{
                    XrActionStateFloat v{XR_TYPE_ACTION_STATE_FLOAT};
                    if(xrGetActionStateFloat(session,&gi,&v)!=XR_SUCCESS || !v.isActive)continue;
                    (k==10?c.trigger:c.squeeze)=v.currentState;
                }
                c.available|=1u<<k;
            }
        }
        packet.flags=0;
        memset(packet.hand,0,sizeof(packet.hand));
        gi.action=grip;
        constexpr auto required=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|
            XR_SPACE_LOCATION_POSITION_TRACKED_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        // Locate the center of the headset in the same LOCAL space at the same predicted time.
        for(int i=0;i<3;i++){
            XrSpace space=viewer;
            if(i<2){
                gi.subactionPath=hands[i];
                XrActionStatePose action{XR_TYPE_ACTION_STATE_POSE};
                XR(xrGetActionStatePose(session,&gi,&action));
                if(!action.isActive)continue;
                space=grips[i];
            }
            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
            if(XR_FAILED(xrLocateSpace(space,base,predicted,&loc))||
                (loc.locationFlags&required)!=required)continue;
            auto p=loc.pose.position;
            auto q=loc.pose.orientation;
            // Existing raw UDP input uses Unity's +Z forward basis.
            float pose[]={p.x,p.y,-p.z,-q.x,-q.y,q.z,q.w};
            memcpy(packet.hand[i],pose,sizeof(pose));
            packet.flags|=1u<<i;
        }
        packet.seq++;
        packet.time=elapsed();
        sent=sendto(sock,&packet,wireSize,MSG_DONTWAIT,(sockaddr*)&target,sizeof(target))==wireSize;
        if(packet.controls[0].pressed & packet.controls[1].pressed & 2u){
            if(exitSince<0)exitSince=packet.time;
            if(packet.time-exitSince>=2){xrRequestExitSession(session);quit=true;}
        }else exitSince=-1;
        // Count successful sends in (first, last], using the first timestamp as baseline.
        if(!samples.empty() && packet.time-samples.back().at>=1){
            samples.clear();
            txHz=leftHz=rightHz=headHz=-1;
        }
        samples.push_back({packet.time,sent,packet.flags});
        while(samples.size()>2 && packet.time-samples[1].at>=0.5) samples.pop_front();
        const double dt=packet.time-samples.front().at;
        if(dt>=0.1 && packet.time>=panel.next){
            int n=0,l=0,r=0,h=0;
            for(size_t k=1;k<samples.size();++k){
                const auto &s=samples[k];
                if(!s.sent)continue;
                ++n;
                if(s.flags&1)++l;
                if(s.flags&2)++r;
                if(s.flags&4)++h;
            }
            txHz=n/dt; leftHz=l/dt; rightHz=r/dt; headHz=h/dt;
        }
    }
    void frame(){
        XrFrameState fs{XR_TYPE_FRAME_STATE};
        XR(xrWaitFrame(session,nullptr,&fs));
        XR(xrBeginFrame(session,nullptr));
        if(state==XR_SESSION_STATE_FOCUSED && fs.shouldRender)sample(fs.predictedDisplayTime);
        else exitSince=-1;
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
        end.displayTime=fs.predictedDisplayTime;
        end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        auto layer=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&panel.quad);
        if(fs.shouldRender && state==XR_SESSION_STATE_FOCUSED && !quit && packet.seq){
            panel.update(packet,txHz,leftHz,rightHz,headHz,sent);
            end.layerCount=1; end.layers=&layer;
        }
        XR(xrEndFrame(session,&end));
    }
    ~App(){
        if(sock>=0)close(sock);
        if(session)xrDestroySession(session);
        if(instance)xrDestroyInstance(instance);
        if(display!=EGL_NO_DISPLAY){
            eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            if(surface)eglDestroySurface(display,surface);
            if(context)eglDestroyContext(display,context);
            eglTerminate(display);
        }
    }
};

static void pollAndroid(android_app* app,int delay){
    android_poll_source *source=nullptr;
    const int id=ALooper_pollOnce(delay,nullptr,nullptr,reinterpret_cast<void**>(&source));
    if(id>=0 && source)source->process(app,source);
}

// Horizon OS may ignore these broadcasts. A successful send only confirms dispatch.
static bool requestWearState(JNIEnv* env, jobject activity, const char* action){
    if(env->PushLocalFrame(8)<0){env->ExceptionClear();return false;}
    auto intentClass=env->FindClass("android/content/Intent");
    auto init=intentClass?env->GetMethodID(intentClass,"<init>","(Ljava/lang/String;)V"):nullptr;
    auto name=init?env->NewStringUTF(action):nullptr;
    auto intent=name?env->NewObject(intentClass,init,name):nullptr;
    auto cls=intent?env->GetObjectClass(activity):nullptr;
    auto send=cls?env->GetMethodID(cls,"sendBroadcast","(Landroid/content/Intent;)V"):nullptr;
    if(send)env->CallVoidMethod(activity,send,intent);
    bool ok=send&&!env->ExceptionCheck();
    if(env->ExceptionCheck()){env->ExceptionDescribe();env->ExceptionClear();}
    env->PopLocalFrame(nullptr);
    return ok;
}

static void onActivityCommand(android_app* app, int32_t cmd){
    if(cmd!=APP_CMD_RESUME)return;
    auto env=static_cast<JNIEnv*>(app->userData);
    bool sent=requestWearState(env,app->activity->clazz,"com.oculus.vrpowermanager.prox_close");
    LOG("Wear override request dispatched: %d",sent);
}

void android_main(android_app* app){
    JNIEnv* env=nullptr;
    auto vm=app->activity->vm;
    vm->AttachCurrentThread(&env,nullptr);
    app->userData=env;
    app->onAppCmd=onActivityCommand;
    ANativeActivity_setWindowFlags(app->activity,AWINDOW_FLAG_KEEP_SCREEN_ON,0);
    try{
        App vr{app};
        vr.init();
        while(!app->destroyRequested && !vr.quit){
            pollAndroid(app,vr.running?0:10);
            if(app->destroyRequested)break;
            vr.events();
            if(vr.running&&!vr.quit)vr.frame();
        }
    }catch(const std::exception& e){LOG("Fatal: %s",e.what());}
    app->onAppCmd=nullptr;
    bool restored=requestWearState(env,app->activity->clazz,"com.oculus.vrpowermanager.automation_disable");
    LOG("Wear restore request dispatched: %d",restored);
    if(!app->destroyRequested)ANativeActivity_finish(app->activity);
    while(!app->destroyRequested)pollAndroid(app,100);
    vm->DetachCurrentThread();
}
