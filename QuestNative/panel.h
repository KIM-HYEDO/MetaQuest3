#pragma once
// Compact 5 x 7 glyphs, column-major, top bit first from LSB.
struct Panel {
    static constexpr int W=800, H=400;
    std::vector<uint32_t> pixels = std::vector<uint32_t>(W*H);
    XrSwapchain swap{};
    std::vector<XrSwapchainImageOpenGLESKHR> textures;
    XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    GLuint upload=0, readFbo=0, drawFbo=0;
    double next=0;

    void text(int x,int y,const char *s,uint32_t color,int scale=4) {
        static const char keys[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.-:+/";
        static const unsigned char font[][5]={
            {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
            {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
            {54,73,73,73,54},{6,73,73,41,30},{126,9,9,9,126},{127,73,73,73,54},
            {62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},
            {62,65,73,73,122},{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},
            {127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},
            {62,65,65,65,62},{127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},
            {70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},
            {63,64,56,64,63},{99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67},
            {0,96,96,0,0},{8,8,8,8,8},{0,54,54,0,0},{8,8,62,8,8},{32,16,8,4,2}
        };
        for(;*s && x+5*scale<W; ++s,x+=6*scale){
            const char *index=strchr(keys,*s);
            if(!index) continue;
            for(int i=0;i<5*scale;i++) for(int j=0;j<7*scale;j++)
                if(font[index-keys][i/scale] & (1<<(j/scale)))
                    pixels[(H-1-y-j)*W+x+i]=color;
        }
    }

    void init(XrSession session,XrSpace viewer){
        uint32_t n=0;
        XR(xrEnumerateSwapchainFormats(session,0,&n,nullptr));
        std::vector<int64_t> formats(n);
        XR(xrEnumerateSwapchainFormats(session,n,&n,formats.data()));
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        ci.format=std::find(formats.begin(),formats.end(),GL_RGBA8)!=formats.end()?GL_RGBA8:GL_SRGB8_ALPHA8;
        ci.width=W; ci.height=H; ci.faceCount=ci.arraySize=ci.mipCount=ci.sampleCount=1;
        XR(xrCreateSwapchain(session,&ci,&swap));
        XR(xrEnumerateSwapchainImages(swap,0,&n,nullptr));
        textures.resize(n,{XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        XR(xrEnumerateSwapchainImages(swap,n,&n,(XrSwapchainImageBaseHeader*)textures.data()));
        glGenFramebuffers(1,&drawFbo);
        glGenFramebuffers(1,&readFbo);
        glGenTextures(1,&upload);
        glBindTexture(GL_TEXTURE_2D,upload);
        glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,W,H);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,upload,0);
        quad.space=viewer;
        quad.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
        quad.pose.orientation.w=1;
        quad.pose.position.z=-1.5f;
        quad.size={1.44f,.72f};
        quad.subImage.swapchain=swap;
        quad.subImage.imageRect.extent={W,H};
    }

    void update(const Packet &p, double hz, double leftHz, double rightHz, double headHz, bool ok, const ReceiverLink& link){
        if(p.time<next) return;
        next=p.time+.1;
        std::fill(pixels.begin(),pixels.end(),0xff211408u);
        char line[80];
        text(36,32,"QUEST POSE",0xffffffff,5);
        if(hz<0) strcpy(line,"TX -- HZ");
        else snprintf(line,sizeof(line),"TX %.2f HZ",hz);
        text(470,36,line,0xffd9e1fb);
        text(36,99,link.label,0xffdfba98,3);
        text(36,148,"METERS     X       Y       Z",0xffdfba98);
        for(int i=0;i<3;i++){
            auto v=p.hand[i];
            if(p.flags&(1u<<i))
                snprintf(line,sizeof(line),"%-6s %+.3f  %+.3f  %+.3f",i==2?"HEAD":i?"RIGHT":"LEFT",v[0],v[1],v[2]);
            else snprintf(line,sizeof(line),"%-6s TRACKING LOST",i==2?"HEAD":i?"RIGHT":"LEFT");
            text(36,182+i*40,line,i==2?0xffffb1d1:i?0xff76b4ff:0xffcedd41);
        }
        if(hz>=0){
            snprintf(line,sizeof(line),"L %.1f HZ   R %.1f HZ   H %.1f HZ",leftHz,rightHz,headHz);
            text(36,306,line,0xffdfba98,3);
        }
        text(36,350,!link.connected?"WAITING":ok?"UDP TX":"UDP SEND ERROR",ok?0xffabed77:0xff7777ff);
        text(380,350,"HOLD Y AND B 2S / EXIT",0xffffffff,3);
        uint32_t index;
        XR(xrAcquireSwapchainImage(swap,nullptr,&index));
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wi.timeout=XR_INFINITE_DURATION;
        XR(xrWaitSwapchainImage(swap,&wi));
        glBindTexture(GL_TEXTURE_2D,upload);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawFbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[index].image,0);
        glBlitFramebuffer(0,0,W,H,0,0,W,H,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
        glFlush();
        XR(xrReleaseSwapchainImage(swap,nullptr));
    }
};
