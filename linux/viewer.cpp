#define main offline_main
#include "main.cpp"
#undef main
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef BEZIER_IMGUI
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>
#endif
#include <set>
#include <map>
#include <numeric>
#include <chrono>

struct V3 { float x,y,z; };
static V3 sub(V3 a,V3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
static float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static V3 cross(V3 a,V3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static V3 norm(V3 a){float l=std::sqrt(dot(a,a));return {a.x/l,a.y/l,a.z/l};}
static std::array<float,16> camera(V3 eye,V3 target,float aspect,bool paper=false) {
    V3 f=norm(sub(target,eye)), r=norm(cross(f,{0,1,0})), u=cross(r,f);
    float view[16]={r.x,u.x,-f.x,0,r.y,u.y,-f.y,0,r.z,u.z,-f.z,0,
                    -dot(r,eye),-dot(u,eye),dot(f,eye),1};
    float t=paper?aspect:1/std::tan(0.5235988f), near=paper?0.01f:0.001f, far=paper?50.0f:100000.0f;
    float proj[16]={t/aspect,0,0,0, 0,-t,0,0, 0,0,far/(near-far),-1,
                    0,0,far*near/(near-far),0};
    std::array<float,16> m{};
    for(int c=0;c<4;c++) for(int row=0;row<4;row++)
        for(int k=0;k<4;k++) m[c*4+row]+=proj[k*4+row]*view[c*4+k];
    return m;
}
// Port of the original benchmark's Perlin noise and camera presets.
static std::array<float,2> noiseDir(int x,int y) {
    x%=289;y%=289;
    auto mod=[](float a,float b){return a-b*std::floor(a/b);};
    float f=float(34*x+1);
    f=mod(f*x,289)+y; f=mod((34*f+1)*f,289);
    f=(f/43-std::floor(f/43))*2-1;
    float a=f-std::round(f),b=std::abs(f)-.5f,l=std::sqrt(a*a+b*b);
    return {a/l,b/l};
}
static float noise2(float x,float y) {
    int ix=int(std::floor(x)),iy=int(std::floor(y));
    float a=x-ix,b=y-iy;
    auto d=[&](int i,int j){auto v=noiseDir(ix+i,iy+j);return v[0]*(a-i)+v[1]*(b-j);};
    auto fade=[](float v){return v*v*v*(v*(v*6-15)+10);};
    auto mix=[](float u,float v,float t){return u+(v-u)*t;};
    return mix(mix(d(0,0),d(0,1),fade(b)),mix(d(1,0),d(1,1),fade(b)),fade(a));
}
static V3 flyPos(float t) {
    return {1+1.75f*noise2(t,.5f),-1.4f+.52f*noise2(t,1.5f),-1+1.3f*noise2(t,2.5f)};
}
static V3 negate(V3 p){return {-p.x,-p.y,-p.z};}
static V3 presetEye(int i) {
    const V3 pos[]={{2.21822309f,-1.44369733f,-1.72433484f},{.553961f,-1.02326f,-.501994f},
                    {.196319f,-1.00085f,-1.70768f},{-1.27653f,-3.06862f,-.0374336f},
                    {.497068f,-1.54455f,-1.56507f},{-.881292f,-1.93695f,-1.16935f}};
    return negate(pos[std::clamp(i,0,5)]);
}
static V3 presetForward(int i) {
    const float yaw[]={-5.26500273f,-3.96f,-6.11002f,-8.57502f,-7.77f,-10.9951f};
    const float pitch[]={.175000027f,.290001f,6.05318f,.770001f,.345001f,.210003f};
    i=std::clamp(i,0,5);
    return {std::cos(pitch[i])*std::sin(yaw[i]),-std::sin(pitch[i]),-std::cos(pitch[i])*std::cos(yaw[i])};
}
struct Viewer {
    Context ctx;
    bool headless=false;
    VkDeviceMemory colorMem{};
    VkImage colorImage{};
    GLFWwindow* window{};
    VkSurfaceKHR surface{};
    VkSwapchainKHR swap{};
    VkRenderPass pass{};
    VkPipeline graphics{}, tessGraphics{}, meshGraphics{};
    VkPipelineLayout meshLayout{};
    VkDescriptorSetLayout graphicsSetLayout{};
    bool meshSupported=false;
    uint32_t meshGroupLimit=0, meshGroupWidth=0;
    PFN_vkCmdDrawMeshTasksIndirectEXT drawMesh=nullptr;
    // Mesh shaders are optional. Require Vulkan 1.2 for SPIR-V 1.4 support.
    bool queryMesh(VkPhysicalDeviceMeshShaderFeaturesEXT& mf) {
        if(ctx.props.apiVersion<VK_API_VERSION_1_2) return false;
        uint32_t n=0; check(vkEnumerateDeviceExtensionProperties(ctx.physical,nullptr,&n,nullptr));
        std::vector<VkExtensionProperties> exts(n);
        check(vkEnumerateDeviceExtensionProperties(ctx.physical,nullptr,&n,exts.data()));
        bool found=false;
        for(auto& e:exts) if(std::strcmp(e.extensionName,VK_EXT_MESH_SHADER_EXTENSION_NAME)==0) found=true;
        if(!found) return false;
        VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; f.pNext=&mf;
        vkGetPhysicalDeviceFeatures2(ctx.physical,&f);
        if(!mf.meshShader) return false;
        VkPhysicalDeviceMeshShaderPropertiesEXT mp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_PROPERTIES_EXT};
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2}; props.pNext=&mp;
        vkGetPhysicalDeviceProperties2(ctx.physical,&props);
        if(mp.maxMeshOutputVertices<192 || mp.maxMeshOutputPrimitives<64 ||
           mp.maxMeshWorkGroupInvocations<16 || mp.maxMeshWorkGroupSize[0]<16) return false;
        // Tile indirect mesh workgroups in X/Y. Keep the rectangular dispatch
        // within both the per-axis and total workgroup limits.
        meshGroupWidth=std::min({256u,mp.maxMeshWorkGroupCount[0],mp.maxMeshWorkGroupTotalCount});
        if(!meshGroupWidth) return false;
        uint32_t rows=std::min(mp.maxMeshWorkGroupCount[1],mp.maxMeshWorkGroupTotalCount/meshGroupWidth);
        meshGroupLimit=uint32_t(std::min<uint64_t>(200000,uint64_t(meshGroupWidth)*rows*16));
        return meshGroupLimit>0;
    }
    void loadMeshCommand() {
        if(meshSupported) {
            drawMesh=reinterpret_cast<PFN_vkCmdDrawMeshTasksIndirectEXT>(vkGetDeviceProcAddr(d(),"vkCmdDrawMeshTasksIndirectEXT"));
            if(!drawMesh) throw std::runtime_error("Mesh indirect command unavailable");
        }
        std::cout<<"Mesh shader: "<<(meshSupported?"supported":"unavailable")<<"\n";
        if(meshSupported) std::cout<<"Mesh dispatch width: "<<meshGroupWidth
                                   <<", leaf capacity: "<<meshGroupLimit<<"\n";
    }
    VkPipelineLayout tessLayout{};
    bool tessSupported=false, pipelineStats=false;
    VkPipelineLayout graphicsLayout{};
    VkImage depth{};
    VkDeviceMemory depthMem{};
    VkImageView depthView{};
    VkExtent2D extent{};
    std::vector<VkImage> images;
    VkFormat colorFormat{};
    bool canCapture=false;
    std::vector<VkImageView> views;
    std::vector<VkFramebuffer> frames;
    VkDevice d() const {return ctx.device;}
    void init() {
        if(!glfwInit()) throw std::runtime_error("GLFW initialization failed");
        glfwWindowHint(GLFW_CLIENT_API,GLFW_NO_API);
        window=glfwCreateWindow(1280,800,"Bezier Vulkan",nullptr,nullptr);
        if(!window) throw std::runtime_error("Window creation failed");
        uint32_t extCount; auto exts=glfwGetRequiredInstanceExtensions(&extCount);
        if(!exts) throw std::runtime_error("No Vulkan window extensions");
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="Bezier viewer"; app.apiVersion=VK_API_VERSION_1_2;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo=&app; ci.enabledExtensionCount=extCount; ci.ppEnabledExtensionNames=exts;
        check(vkCreateInstance(&ci,nullptr,&ctx.instance));
        check(glfwCreateWindowSurface(ctx.instance,window,nullptr,&surface));
        uint32_t count=0; check(vkEnumeratePhysicalDevices(ctx.instance,&count,nullptr));
        std::vector<VkPhysicalDevice> devs(count); check(vkEnumeratePhysicalDevices(ctx.instance,&count,devs.data()));
        int best=-1;
        for(auto dev:devs) {
            VkPhysicalDeviceProperties prop; vkGetPhysicalDeviceProperties(dev,&prop);
            uint32_t n=0; vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,nullptr);
            std::vector<VkQueueFamilyProperties> qs(n); vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,qs.data());
            for(uint32_t i=0;i<n;i++) {
                VkBool32 present=0; check(vkGetPhysicalDeviceSurfaceSupportKHR(dev,i,surface,&present));
                if(present && (qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) {
                    int score=prop.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?2:1;
                    if(score>best) {best=score;ctx.physical=dev;ctx.family=i;ctx.props=prop;}
                    break;
                }
            }
        }
        if(best<0) throw std::runtime_error("No combined graphics/compute/present queue");
        vkGetPhysicalDeviceMemoryProperties(ctx.physical,&ctx.memoryProps);
        float priority=1;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex=ctx.family; qi.queueCount=1; qi.pQueuePriorities=&priority;
        VkPhysicalDeviceMeshShaderFeaturesEXT mf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT};
        meshSupported=queryMesh(mf);
        mf.taskShader=VK_FALSE;
        const char* extensions[]={VK_KHR_SWAPCHAIN_EXTENSION_NAME,VK_EXT_MESH_SHADER_EXTENSION_NAME};
        VkPhysicalDeviceFeatures supported{}, enabled{};
        vkGetPhysicalDeviceFeatures(ctx.physical,&supported);
        tessSupported=supported.tessellationShader && ctx.props.limits.maxTessellationPatchSize>=16;
        enabled.tessellationShader=tessSupported;
        pipelineStats=supported.pipelineStatisticsQuery;
        enabled.pipelineStatisticsQuery=pipelineStats;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.pEnabledFeatures=&enabled;
        di.queueCreateInfoCount=1; di.pQueueCreateInfos=&qi;
        di.enabledExtensionCount=meshSupported?2:1; di.ppEnabledExtensionNames=extensions;
        if(meshSupported) { mf.meshShader=VK_TRUE; mf.multiviewMeshShader=VK_FALSE;
            mf.primitiveFragmentShadingRateMeshShader=VK_FALSE; mf.meshShaderQueries=VK_FALSE; di.pNext=&mf; }
        check(vkCreateDevice(ctx.physical,&di,nullptr,&ctx.device));
        vkGetDeviceQueue(d(),ctx.family,0,&ctx.queue);
        loadMeshCommand();
        std::cout<<"Vulkan device: "<<ctx.props.deviceName<<"\n";
        createSwap();
    }
    void initHeadless(uint32_t width,uint32_t height) {
        headless=true; extent={width,height};
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="Bezier offscreen";app.apiVersion=VK_API_VERSION_1_2;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ci.pApplicationInfo=&app;
        check(vkCreateInstance(&ci,nullptr,&ctx.instance));
        uint32_t count=0;check(vkEnumeratePhysicalDevices(ctx.instance,&count,nullptr));
        std::vector<VkPhysicalDevice> devs(count);
        check(vkEnumeratePhysicalDevices(ctx.instance,&count,devs.data()));
        int best=-1;
        for(auto dev:devs) {
            VkPhysicalDeviceProperties prop;vkGetPhysicalDeviceProperties(dev,&prop);
            uint32_t n=0;vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,nullptr);
            std::vector<VkQueueFamilyProperties> qs(n);vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,qs.data());
            for(uint32_t i=0;i<n;i++) if((qs[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT))==
                                                       (VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT)) {
                int score=prop.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?2:
                          prop.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU?1:0;
                if(score>best){best=score;ctx.physical=dev;ctx.family=i;ctx.props=prop;}
                break;
            }
        }
        if(best<0) throw std::runtime_error("No graphics/compute Vulkan queue");
        if(width>ctx.props.limits.maxImageDimension2D || height>ctx.props.limits.maxImageDimension2D)
            throw std::runtime_error("Image size exceeds device limit");
        vkGetPhysicalDeviceMemoryProperties(ctx.physical,&ctx.memoryProps);
        VkPhysicalDeviceFeatures supported{},enabled{};
        vkGetPhysicalDeviceFeatures(ctx.physical,&supported);
        tessSupported=supported.tessellationShader && ctx.props.limits.maxTessellationPatchSize>=16;
        enabled.tessellationShader=tessSupported;
        pipelineStats=supported.pipelineStatisticsQuery;
        enabled.pipelineStatisticsQuery=pipelineStats;
        float priority=1;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex=ctx.family;qi.queueCount=1;qi.pQueuePriorities=&priority;
        VkPhysicalDeviceMeshShaderFeaturesEXT mf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT};
        meshSupported=queryMesh(mf);
        mf.taskShader=VK_FALSE; mf.multiviewMeshShader=VK_FALSE;
        mf.primitiveFragmentShadingRateMeshShader=VK_FALSE; mf.meshShaderQueries=VK_FALSE;
        const char* extension=VK_EXT_MESH_SHADER_EXTENSION_NAME;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};di.pEnabledFeatures=&enabled;
        if(meshSupported) {mf.meshShader=VK_TRUE; di.pNext=&mf; di.enabledExtensionCount=1; di.ppEnabledExtensionNames=&extension;}
        di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;
        check(vkCreateDevice(ctx.physical,&di,nullptr,&ctx.device));vkGetDeviceQueue(d(),ctx.family,0,&ctx.queue);
        loadMeshCommand();
        std::cout<<"Vulkan device: "<<ctx.props.deviceName<<"\n";
        colorFormat=VK_FORMAT_R8G8B8A8_UNORM;canCapture=true;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType=VK_IMAGE_TYPE_2D;ii.format=colorFormat;ii.extent={width,height,1};
        ii.mipLevels=1;ii.arrayLayers=1;ii.samples=VK_SAMPLE_COUNT_1_BIT;ii.tiling=VK_IMAGE_TILING_OPTIMAL;
        ii.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        check(vkCreateImage(d(),&ii,nullptr,&colorImage));
        VkMemoryRequirements req;vkGetImageMemoryRequirements(d(),colorImage,&req);
        uint32_t mt=0;for(;mt<ctx.memoryProps.memoryTypeCount;mt++) if(req.memoryTypeBits&(1u<<mt)) break;
        if(mt==ctx.memoryProps.memoryTypeCount) throw std::runtime_error("No color memory");
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.allocationSize=req.size;ai.memoryTypeIndex=mt;
        check(vkAllocateMemory(d(),&ai,nullptr,&colorMem));check(vkBindImageMemory(d(),colorImage,colorMem,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=colorImage;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=colorFormat;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VkImageView view;check(vkCreateImageView(d(),&vi,nullptr,&view));views.push_back(view);images.push_back(colorImage);
        createAttachments(colorFormat,true);
    }
    VkShaderModule module(const char* name) {
        auto code=readSpv(name);
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize=code.size()*4; ci.pCode=code.data();
        VkShaderModule m; check(vkCreateShaderModule(d(),&ci,nullptr,&m)); return m;
    }
    void createSwap() {
        VkSurfaceCapabilitiesKHR caps; check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx.physical,surface,&caps));
        uint32_t n=0; check(vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical,surface,&n,nullptr));
        std::vector<VkSurfaceFormatKHR> formats(n); check(vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physical,surface,&n,formats.data()));
        if(formats.empty()) throw std::runtime_error("No surface formats");
        auto fmt=formats[0];
        for(auto f:formats) if(f.format==VK_FORMAT_B8G8R8A8_SRGB && f.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) fmt=f;
        if(fmt.format==VK_FORMAT_UNDEFINED) fmt.format=VK_FORMAT_B8G8R8A8_UNORM;
        int w,h; glfwGetFramebufferSize(window,&w,&h);
        extent=caps.currentExtent;
        if(extent.width==UINT32_MAX) extent={std::clamp(uint32_t(w),caps.minImageExtent.width,caps.maxImageExtent.width),
                                             std::clamp(uint32_t(h),caps.minImageExtent.height,caps.maxImageExtent.height)};
        uint32_t imageCount=caps.minImageCount+1;
        if(caps.maxImageCount && imageCount>caps.maxImageCount) imageCount=caps.maxImageCount;
        VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        sc.surface=surface; sc.minImageCount=imageCount; sc.imageFormat=fmt.format; sc.imageColorSpace=fmt.colorSpace;
        sc.imageExtent=extent; sc.imageArrayLayers=1; sc.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        colorFormat=fmt.format;
        canCapture=(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) &&
            (fmt.format==VK_FORMAT_B8G8R8A8_SRGB || fmt.format==VK_FORMAT_B8G8R8A8_UNORM ||
             fmt.format==VK_FORMAT_R8G8B8A8_SRGB || fmt.format==VK_FORMAT_R8G8B8A8_UNORM);
        if(canCapture) sc.imageUsage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE; sc.preTransform=caps.currentTransform;
        sc.compositeAlpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if(!(caps.supportedCompositeAlpha & sc.compositeAlpha)) {
            for(auto a:{VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
                if(caps.supportedCompositeAlpha & a){sc.compositeAlpha=a;break;}
        }
        sc.presentMode=VK_PRESENT_MODE_FIFO_KHR; sc.clipped=VK_TRUE;
        check(vkCreateSwapchainKHR(d(),&sc,nullptr,&swap));
        check(vkGetSwapchainImagesKHR(d(),swap,&n,nullptr));
        images.resize(n); check(vkGetSwapchainImagesKHR(d(),swap,&n,images.data()));
        for(auto img:images) {
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image=img; vi.viewType=VK_IMAGE_VIEW_TYPE_2D; vi.format=fmt.format;
            vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            VkImageView v; check(vkCreateImageView(d(),&vi,nullptr,&v)); views.push_back(v);
        }
        createAttachments(fmt.format,false);
    }
    void createAttachments(VkFormat format,bool offscreen) {
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType=VK_IMAGE_TYPE_2D; ii.format=VK_FORMAT_D32_SFLOAT; ii.extent={extent.width,extent.height,1};
        ii.mipLevels=1; ii.arrayLayers=1; ii.samples=VK_SAMPLE_COUNT_1_BIT; ii.tiling=VK_IMAGE_TILING_OPTIMAL;
        ii.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; ii.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        check(vkCreateImage(d(),&ii,nullptr,&depth));
        VkMemoryRequirements req; vkGetImageMemoryRequirements(d(),depth,&req);
        uint32_t mt=0;
        for(;mt<ctx.memoryProps.memoryTypeCount;mt++) if(req.memoryTypeBits & (1u<<mt)) break;
        if(mt==ctx.memoryProps.memoryTypeCount) throw std::runtime_error("No depth memory");
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize=req.size; ai.memoryTypeIndex=mt;
        check(vkAllocateMemory(d(),&ai,nullptr,&depthMem)); check(vkBindImageMemory(d(),depth,depthMem,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=depth; vi.viewType=VK_IMAGE_VIEW_TYPE_2D; vi.format=ii.format; vi.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
        check(vkCreateImageView(d(),&vi,nullptr,&depthView));
        VkAttachmentDescription at[2]{};
        at[0].format=format; at[0].samples=VK_SAMPLE_COUNT_1_BIT; at[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
        at[0].storeOp=VK_ATTACHMENT_STORE_OP_STORE; at[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        at[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE; at[0].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        at[0].finalLayout=offscreen?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        at[1]=at[0]; at[1].format=ii.format; at[1].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference col{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, dep{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sp{}; sp.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
        sp.colorAttachmentCount=1; sp.pColorAttachments=&col; sp.pDepthStencilAttachment=&dep;
        VkSubpassDependency dependency{}; dependency.srcSubpass=VK_SUBPASS_EXTERNAL; dependency.dstSubpass=0;
        dependency.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.dstStageMask=dependency.srcStageMask;
        dependency.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rp.attachmentCount=2; rp.pAttachments=at; rp.subpassCount=1; rp.pSubpasses=&sp;
        rp.dependencyCount=1; rp.pDependencies=&dependency;
        check(vkCreateRenderPass(d(),&rp,nullptr,&pass));
        for(auto v:views) {
            VkImageView attachments[]={v,depthView};
            VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fi.renderPass=pass; fi.attachmentCount=2; fi.pAttachments=attachments;
            fi.width=extent.width; fi.height=extent.height; fi.layers=1;
            VkFramebuffer fb; check(vkCreateFramebuffer(d(),&fi,nullptr,&fb)); frames.push_back(fb);
        }
        if(graphicsLayout) createGraphics();
        if(tessLayout) createGraphics(true);
        if(meshLayout) createGraphics(false,true);
    }
    void createGraphics(bool tess=false,bool mesh=false) {
        if(!graphicsLayout) {
            VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,80};
            VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            li.setLayoutCount=1; li.pSetLayouts=&graphicsSetLayout;
            li.pushConstantRangeCount=1; li.pPushConstantRanges=&pc;
            check(vkCreatePipelineLayout(d(),&li,nullptr,&graphicsLayout));
        }
        VkShaderModule vs=module(mesh?"view_mesh_mesh":tess?"tess_vert":"view_vert"), fs=module("view_frag");
        VkShaderModule tc=tess?module("tess_tesc"):VK_NULL_HANDLE;
        VkShaderModule te=tess?module("tess_tese"):VK_NULL_HANDLE;
        VkPipelineShaderStageCreateInfo stages[4]{};
        for(auto& s:stages) s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage=mesh?VK_SHADER_STAGE_MESH_BIT_EXT:VK_SHADER_STAGE_VERTEX_BIT; stages[0].module=vs; stages[0].pName="main";
        stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module=fs; stages[1].pName="main";
        if(tess) {
            stages[2].stage=VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT; stages[2].module=tc; stages[2].pName="main";
            stages[3].stage=VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT; stages[3].module=te; stages[3].pName="main";
        }
        VkVertexInputBindingDescription binding{0,48,VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[3]={{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32A32_SFLOAT,16},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,32}};
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vin.vertexBindingDescriptionCount=1; vin.pVertexBindingDescriptions=&binding;
        vin.vertexAttributeDescriptionCount=3; vin.pVertexAttributeDescriptions=attrs;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=tess?VK_PRIMITIVE_TOPOLOGY_PATCH_LIST:VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        if(tess || mesh) {vin.vertexBindingDescriptionCount=0;vin.vertexAttributeDescriptionCount=0;}
        VkPipelineTessellationStateCreateInfo ts{VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO};
        ts.patchControlPoints=16;
        VkViewport vp{0,0,float(extent.width),float(extent.height),0,1}; VkRect2D sc{{0,0},extent};
        VkPipelineViewportStateCreateInfo vpci{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vpci.viewportCount=1; vpci.pViewports=&vp; vpci.scissorCount=1; vpci.pScissors=&sc;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode=VK_POLYGON_MODE_FILL; rs.cullMode=VK_CULL_MODE_NONE; rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth=1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable=VK_TRUE; ds.depthWriteEnable=VK_TRUE; ds.depthCompareOp=VK_COMPARE_OP_LESS;
        VkPipelineColorBlendAttachmentState ba{}; ba.colorWriteMask=15;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount=1; blend.pAttachments=&ba;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount=tess?4:2; pi.pStages=stages;
        if(!mesh) {pi.pVertexInputState=&vin; pi.pInputAssemblyState=&ia;}
        if(tess) pi.pTessellationState=&ts;
        pi.pViewportState=&vpci; pi.pRasterizationState=&rs; pi.pMultisampleState=&ms;
        pi.pDepthStencilState=&ds; pi.pColorBlendState=&blend; pi.layout=mesh?meshLayout:tess?tessLayout:graphicsLayout; pi.renderPass=pass;
        auto result=vkCreateGraphicsPipelines(d(),VK_NULL_HANDLE,1,&pi,nullptr,mesh?&meshGraphics:tess?&tessGraphics:&graphics);
        vkDestroyShaderModule(d(),vs,nullptr); vkDestroyShaderModule(d(),fs,nullptr);
        if(tc) vkDestroyShaderModule(d(),tc,nullptr);
        if(te) vkDestroyShaderModule(d(),te,nullptr);
        check(result);
    }
    void destroySwap() {
        if(meshGraphics) vkDestroyPipeline(d(),meshGraphics,nullptr);
        meshGraphics=VK_NULL_HANDLE;
        if(tessGraphics) vkDestroyPipeline(d(),tessGraphics,nullptr);
        tessGraphics=VK_NULL_HANDLE;
        if(graphics) vkDestroyPipeline(d(),graphics,nullptr);
        graphics=VK_NULL_HANDLE;
        for(auto f:frames) vkDestroyFramebuffer(d(),f,nullptr); frames.clear();
        for(auto v:views) vkDestroyImageView(d(),v,nullptr); views.clear(); images.clear();
        if(depthView) vkDestroyImageView(d(),depthView,nullptr);
        if(depth) vkDestroyImage(d(),depth,nullptr);
        if(depthMem) vkFreeMemory(d(),depthMem,nullptr);
        depthView=VK_NULL_HANDLE; depth=VK_NULL_HANDLE; depthMem=VK_NULL_HANDLE;
        if(pass) vkDestroyRenderPass(d(),pass,nullptr); pass=VK_NULL_HANDLE;
        if(colorImage) vkDestroyImage(d(),colorImage,nullptr);
        if(colorMem) vkFreeMemory(d(),colorMem,nullptr);
        colorImage=VK_NULL_HANDLE;colorMem=VK_NULL_HANDLE;
        if(swap) vkDestroySwapchainKHR(d(),swap,nullptr); swap=VK_NULL_HANDLE;
    }
    ~Viewer() {
        if(d()) {
            vkDeviceWaitIdle(d()); destroySwap();
            if(meshLayout) vkDestroyPipelineLayout(d(),meshLayout,nullptr);
            if(tessLayout) vkDestroyPipelineLayout(d(),tessLayout,nullptr);
            if(graphicsLayout) vkDestroyPipelineLayout(d(),graphicsLayout,nullptr);
        }
        if(surface) vkDestroySurfaceKHR(ctx.instance,surface,nullptr);
        if(window) glfwDestroyWindow(window);
        glfwTerminate();
    }
};
struct Quad { uint32_t patch, packed; };
static_assert(sizeof(Quad)==8);
#ifdef BEZIER_IMGUI
struct Panel {
    VkDevice device{};
    VkDescriptorPool pool{};
    bool initialized=false;
    void init(Viewer& v,VkCommandBuffer cmd) {
        device=v.d();
        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,128};
        VkDescriptorPoolCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        ci.flags=VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        ci.maxSets=128;ci.poolSizeCount=1;ci.pPoolSizes=&size;
        check(vkCreateDescriptorPool(device,&ci,nullptr,&pool));
        IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGui::StyleColorsDark();
        ImGui_ImplGlfw_InitForVulkan(v.window,true);
        VkPhysicalDeviceProperties props=v.ctx.props;
        ImGui_ImplVulkan_InitInfo info{};
        info.Instance=v.ctx.instance;info.PhysicalDevice=v.ctx.physical;info.Device=device;
        info.QueueFamily=v.ctx.family;info.Queue=v.ctx.queue;info.DescriptorPool=pool;
        info.MinImageCount=2;info.ImageCount=uint32_t(v.images.size());
        info.MSAASamples=VK_SAMPLE_COUNT_1_BIT;
        if(!ImGui_ImplVulkan_Init(&info,v.pass)) throw std::runtime_error("ImGui Vulkan init failed");
        initialized=true;
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd,&bi));
        ImGui_ImplVulkan_CreateFontsTexture(cmd);
        check(vkEndCommandBuffer(cmd));
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cmd;
        check(vkQueueSubmit(v.ctx.queue,1,&si,VK_NULL_HANDLE));check(vkQueueWaitIdle(v.ctx.queue));
        ImGui_ImplVulkan_DestroyFontUploadObjects();
    }
    ~Panel() {
        if(device) vkDeviceWaitIdle(device);
        if(initialized) {ImGui_ImplVulkan_Shutdown();ImGui_ImplGlfw_Shutdown();ImGui::DestroyContext();}
        if(pool) vkDestroyDescriptorPool(device,pool,nullptr);
    }
};
#endif
static int runViewer(const char* path,int frameLimit,bool initialTess,bool initialMesh,float initialEpsilon,float lambda,int cameraIndex,
                     const std::string& output,uint32_t width,uint32_t height,const std::string& statsPath,int orbitFrames,bool paperCamera,bool reference) {
    bool headless=!output.empty();
    std::ifstream in(path); if(!in) throw std::runtime_error("Cannot open input");
    std::vector<Vec> points; std::string line;
    while(std::getline(in,line)) if(line.rfind("v ",0)==0) {
        Vec p{0,0,0,1};
        if(sscanf(line.c_str(),"v %f %f %f",&p[0],&p[1],&p[2])!=3) throw std::runtime_error("Invalid vertex");
        points.push_back(p);
    }
    if(points.empty() || points.size()%17) throw std::runtime_error("Expected 17 vertices per patch");
    uint32_t n=uint32_t(points.size()/17);
    if(points.size()/17>16777216u) throw std::runtime_error("Too many patches for vertex patch IDs");
    V3 lo{points[0][0],points[0][1],points[0][2]}, hi=lo;
    for(size_t i=0;i<points.size();i++) if(i%17!=16) {
        auto p=points[i]; lo={std::min(lo.x,p[0]),std::min(lo.y,p[1]),std::min(lo.z,p[2])};
        hi={std::max(hi.x,p[0]),std::max(hi.y,p[1]),std::max(hi.z,p[2])};
    }
    V3 target{(lo.x+hi.x)/2,(lo.y+hi.y)/2,(lo.z+hi.z)/2};
    V3 span=sub(hi,lo);
    float distance=std::max(0.01f,std::sqrt(dot(span,span))*1.2f);
    float yaw=0.65f+float(cameraIndex)*1.04719755f,pitch=0.35f,tol=initialEpsilon;
    if(!std::isfinite(tol) || tol<=0 || !std::isfinite(lambda) || lambda<0 || lambda>1)
        throw std::runtime_error("Invalid epsilon or lambda");
    Viewer v; if(headless) v.initHeadless(width,height); else v.init();
    auto d=v.d(); auto& ctx=v.ctx;
    if(initialMesh && !v.meshSupported) throw std::runtime_error("VK_EXT_mesh_shader unavailable (requires Vulkan 1.2)");
    const uint32_t cap=initialMesh?std::min(200000u,v.meshGroupLimit):200000u;
    if((uint64_t(n)+63)/64>ctx.props.limits.maxComputeWorkGroupCount[0] ||
       (uint64_t(cap)+63)/64>ctx.props.limits.maxComputeWorkGroupCount[0])
        throw std::runtime_error("Too many patches");
    auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    auto p=ctx.make(points.size()*sizeof(Vec),storage);
    auto cells=ctx.make(uint64_t(cap)*sizeof(Quad),storage);
    auto counter=ctx.make(16,storage);
    auto args=ctx.make(16,storage|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
    auto vertices=ctx.make(initialMesh?48: uint64_t(cap)*12*48,storage|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    auto levels=ctx.make(112,storage);
    auto dispatch=ctx.make(12,storage|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
    auto workQueue=ctx.make(uint64_t(cap)*2*sizeof(Quad),storage);
    auto queueCounts=ctx.make(16,storage);
    memcpy(p.data,points.data(),points.size()*sizeof(Vec));
    std::array<Buffer,9> bs{p,cells,counter,args,vertices,levels,dispatch,workQueue,queueCounts};
    std::array<VkDescriptorSetLayoutBinding,9> bindings{};
    for(uint32_t i=0;i<9;i++) bindings[i]={i,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,
        i>=7 ? VK_SHADER_STAGE_COMPUTE_BIT :
        VK_SHADER_STAGE_COMPUTE_BIT | (v.tessSupported ? (VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT|VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT) : 0u) |
        (v.meshSupported ? VK_SHADER_STAGE_MESH_BIT_EXT : 0u) |
        (i==0 ? VK_SHADER_STAGE_FRAGMENT_BIT : 0u),nullptr};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount=9; li.pBindings=bindings.data();
    VkDescriptorSetLayout sl; check(vkCreateDescriptorSetLayout(d,&li,nullptr,&sl));
    v.graphicsSetLayout=sl;
    v.createGraphics();
    if(v.meshSupported) {
        VkPushConstantRange mpc{VK_SHADER_STAGE_MESH_BIT_EXT|VK_SHADER_STAGE_FRAGMENT_BIT,0,80};
        VkPipelineLayoutCreateInfo ml{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        ml.setLayoutCount=1; ml.pSetLayouts=&sl; ml.pushConstantRangeCount=1; ml.pPushConstantRanges=&mpc;
        check(vkCreatePipelineLayout(d,&ml,nullptr,&v.meshLayout));
        v.createGraphics(false,true);
    }
    if(v.tessSupported) {
        VkPushConstantRange tpc{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,0,80};
        VkPipelineLayoutCreateInfo tl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        tl.setLayoutCount=1;tl.pSetLayouts=&sl;tl.pushConstantRangeCount=1;tl.pPushConstantRanges=&tpc;
        check(vkCreatePipelineLayout(d,&tl,nullptr,&v.tessLayout));
        v.createGraphics(true);
    }
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Params)};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount=1; pli.pSetLayouts=&sl; pli.pushConstantRangeCount=1; pli.pPushConstantRanges=&range;
    VkPipelineLayout layout; check(vkCreatePipelineLayout(d,&pli,nullptr,&layout));
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,9};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets=1; dpi.poolSizeCount=1; dpi.pPoolSizes=&ps;
    VkDescriptorPool pool; check(vkCreateDescriptorPool(d,&dpi,nullptr,&pool));
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool=pool; dai.descriptorSetCount=1; dai.pSetLayouts=&sl;
    VkDescriptorSet set; check(vkAllocateDescriptorSets(d,&dai,&set));
    std::array<VkDescriptorBufferInfo,9> infos{};
    std::array<VkWriteDescriptorSet,9> writes{};
    for(uint32_t i=0;i<9;i++) {
        infos[i]={bs[i].buffer,0,bs[i].size};
        writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; writes[i].dstSet=set;
        writes[i].dstBinding=i; writes[i].descriptorCount=1; writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo=&infos[i];
    }
    vkUpdateDescriptorSets(d,9,writes.data(),0,nullptr);
    auto classify=pipeline(d,layout,"view_classify_comp");
    auto queuePrepare=pipeline(d,layout,"view_queue_prepare_comp");
    auto prepare=pipeline(d,layout,"view_prepare_comp");
    auto emit=pipeline(d,layout,"view_emit_comp");
    VkPipeline meshPrepare=initialMesh?pipeline(d,layout,"view_mesh_prepare_comp"):VK_NULL_HANDLE;
    VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.queueFamilyIndex=ctx.family;
    VkCommandPool cp; check(vkCreateCommandPool(d,&cpi,nullptr,&cp));
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool=cp; cai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount=1;
    VkCommandBuffer cmd; check(vkAllocateCommandBuffers(d,&cai,&cmd));
#ifdef BEZIER_IMGUI
    Panel panel; if(!headless) {panel.init(v,cmd); check(vkResetCommandPool(d,cp,0));}
#endif

    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore available, finished;
    check(vkCreateSemaphore(d,&sci,nullptr,&available)); check(vkCreateSemaphore(d,&sci,nullptr,&finished));
    if(initialTess && !v.tessSupported) throw std::runtime_error("Hardware tessellation unsupported");
    int flags=0; bool tessMode=initialTess, meshMode=initialMesh, modeKeyWasDown=false; bool keyWasDown[4]={};
    bool captureWasDown=false;
    int framesRendered=0;
    auto start=std::chrono::steady_clock::now();
    uint32_t familyCount=0;
    vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical,&familyCount,nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical,&familyCount,families.data());
    uint32_t timestampBits=families[ctx.family].timestampValidBits;
    VkQueryPool queries=VK_NULL_HANDLE;
    if(timestampBits) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType=VK_QUERY_TYPE_TIMESTAMP; qi.queryCount=3;
        check(vkCreateQueryPool(d,&qi,nullptr,&queries));
    }
    VkQueryPool primitiveQuery=VK_NULL_HANDLE;
    if(v.pipelineStats && !statsPath.empty()) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType=VK_QUERY_TYPE_PIPELINE_STATISTICS;qi.queryCount=1;
        qi.pipelineStatistics=VK_QUERY_PIPELINE_STATISTIC_CLIPPING_INVOCATIONS_BIT;
        check(vkCreateQueryPool(d,&qi,nullptr,&primitiveQuery));
    }
    std::ofstream stats;
    if(!statsPath.empty()) {
        stats.open(statsPath);
        if(!stats) throw std::runtime_error("Cannot open stats file");
        stats<<"frame,mode,compute_ms,graphics_ms,leaves,wedges,triangles,depth,overflow\n";
    }
    double computeMs=0, graphicsMs=0;
    bool dragging=false; double oldX=0,oldY=0,scroll=0;
    if(!headless) glfwSetWindowUserPointer(v.window,&scroll);
    static GLFWscrollfun previousScroll=nullptr;
    if(!headless) previousScroll=glfwSetScrollCallback(v.window,[](GLFWwindow* w,double x,double y){
        if(previousScroll) previousScroll(w,x,y);
#ifdef BEZIER_IMGUI
        if(ImGui::GetIO().WantCaptureMouse) return;
#endif
        *static_cast<double*>(glfwGetWindowUserPointer(w))+=y;
    });
    std::cout<<"Drag left mouse to orbit, scroll to zoom, +/- change tolerance, Esc exits.\n";
    if(headless && frameLimit==0) frameLimit=1;
    while(headless ? framesRendered<frameLimit : !glfwWindowShouldClose(v.window)) {
      int w=int(v.extent.width),h=int(v.extent.height);
      if(!headless) {
        glfwPollEvents();
        if(glfwGetKey(v.window,GLFW_KEY_ESCAPE)==GLFW_PRESS) break;
        glfwGetFramebufferSize(v.window,&w,&h);
        if(w==0 || h==0){glfwWaitEvents();continue;}
        if(uint32_t(w)!=v.extent.width || uint32_t(h)!=v.extent.height) {
            check(vkDeviceWaitIdle(d)); v.destroySwap(); v.createSwap();
        }
#ifdef BEZIER_IMGUI
        if(!headless) {
        ImGui_ImplVulkan_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
        ImGui::Begin("Bezier parameters");
        if(v.tessSupported && !meshMode) ImGui::Checkbox("Hardware tessellation",&tessMode);
        else ImGui::TextUnformatted("Hardware tessellation unavailable");
        ImGui::SliderFloat("Pixel error",&tol,0.01f,100.0f,"%.3f",ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Lambda",&lambda,0.0f,1.0f);
        ImGui::CheckboxFlags("Triangle wireframe",&flags,1);
        ImGui::CheckboxFlags("Patch borders",&flags,2);
        ImGui::CheckboxFlags("Hex texture",&flags,4);
        ImGui::Text("GPU compute %.3f ms",computeMs/std::max(1,framesRendered));
        ImGui::Text("GPU graphics %.3f ms",graphicsMs/std::max(1,framesRendered));
        ImGui::End(); ImGui::Render();
        }
#endif
        bool modeKey=glfwGetKey(v.window,GLFW_KEY_2)==GLFW_PRESS;
        if(modeKey && !modeKeyWasDown && v.tessSupported && !meshMode) tessMode=!tessMode;
        modeKeyWasDown=modeKey;
        int keys[4]={GLFW_KEY_1,GLFW_KEY_B,GLFW_KEY_T,GLFW_KEY_0};
        for(int k=0;k<4;k++) {
            bool pressed=glfwGetKey(v.window,keys[k])==GLFW_PRESS;
            if(pressed && !keyWasDown[k]) { if(k==3) flags=0; else flags^=1<<k; }
            keyWasDown[k]=pressed;
        }
        double x,y; glfwGetCursorPos(v.window,&x,&y);
        bool down=glfwGetMouseButton(v.window,GLFW_MOUSE_BUTTON_LEFT)==GLFW_PRESS;
#ifdef BEZIER_IMGUI
        if(ImGui::GetIO().WantCaptureMouse) down=false;
#endif
        if(down && dragging) {
            yaw+=float(x-oldX)*0.005f;
            pitch=std::clamp(pitch+float(y-oldY)*0.005f,-1.5f,1.5f);
        }
        dragging=down; oldX=x; oldY=y;
        distance=std::clamp(distance*std::exp(float(-scroll)*0.12f),0.001f,1000000.0f); scroll=0;
        if(glfwGetKey(v.window,GLFW_KEY_EQUAL)==GLFW_PRESS) tol=std::max(0.01f,tol*0.98f);
        if(glfwGetKey(v.window,GLFW_KEY_MINUS)==GLFW_PRESS) tol=std::min(100.0f,tol/0.98f);
      }
        float angle=orbitFrames>0 ? yaw+6.283185307f*float(framesRendered % orbitFrames)/float(orbitFrames) : yaw;
        V3 eye{target.x+distance*std::cos(pitch)*std::sin(angle),
               target.y+distance*std::sin(pitch),target.z+distance*std::cos(pitch)*std::cos(angle)};
        V3 look=target;
        if(paperCamera) {
            V3 direction;
            if(orbitFrames>0) {
                float t=float(framesRendered % orbitFrames)*.01f;
                eye=negate(flyPos(t));
                direction=norm(sub(negate(flyPos(t+.01f)),eye));
            } else {
                eye=presetEye(cameraIndex);
                direction=presetForward(cameraIndex);
            }
            look={eye.x+direction.x,eye.y+direction.y,eye.z+direction.z};
        }
        auto mat=camera(eye,look,float(v.extent.width)/v.extent.height,paperCamera);
        std::array<float,28> scene{};
        std::copy(mat.begin(),mat.end(),scene.begin());
        scene[16]=eye.x;scene[17]=eye.y;scene[18]=eye.z;scene[19]=1;
        V3 forward=norm(sub(look,eye));
        scene[20]=forward.x;scene[21]=forward.y;scene[22]=forward.z;
        scene[24]=paperCamera ? tol*2.0f/float(w) : tol*1.1547005f/float(h); scene[25]=lambda; scene[26]=reference?1.0f:0.0f;
        memcpy(levels.data,scene.data(),sizeof(scene));
        memset(counter.data,0,16);
        memset(queueCounts.data,0,16);
        bool captureKey=!headless && glfwGetKey(v.window,GLFW_KEY_F5)==GLFW_PRESS;
        bool capture=(headless && framesRendered==frameLimit-1) || (captureKey && !captureWasDown && v.canCapture);
        captureWasDown=captureKey;
        Buffer shot{};
        if(capture) shot=ctx.make(VkDeviceSize(v.extent.width)*v.extent.height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        uint32_t image=0;
        VkResult acq=VK_SUCCESS;
        if(!headless) {
        acq=vkAcquireNextImageKHR(d,v.swap,UINT64_MAX,available,VK_NULL_HANDLE,&image);
        if(acq==VK_ERROR_OUT_OF_DATE_KHR){check(vkDeviceWaitIdle(d));v.destroySwap();v.createSwap();continue;}
        if(acq!=VK_SUBOPTIMAL_KHR) check(acq);
        }
        check(vkResetCommandPool(d,cp,0));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; check(vkBeginCommandBuffer(cmd,&bi));
        if(primitiveQuery) vkCmdResetQueryPool(cmd,primitiveQuery,0,1);
        // MAX_EI_DEPTH in the original is 6. Both Vulkan indirect paths
        // share this limit so their geometry remains comparable.
        Params params{n,cap,6,tol,{eye.x,eye.y,eye.z,meshMode?float(v.meshGroupWidth):1.0f}};
        if(queries) {
            vkCmdResetQueryPool(cmd,queries,0,3);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,queries,0);
        }
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),&params);
        if(!tessMode) {
        // Ping-pong compact Quad queues, as in the original ExecuteIndirect path.
        for(uint32_t level=0;level<params.depth;level++) {
            params.eye[3]=float(level);
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),&params);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,classify);
            if(level==0) vkCmdDispatch(cmd,(n+63)/64,1,1);
            else vkCmdDispatchIndirect(cmd,dispatch.buffer,0);
            barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
            if(level+1<params.depth) {
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,queuePrepare);
                vkCmdDispatch(cmd,1,1,1);
                barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                        VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
            }
        }
        params.eye[3]=meshMode?float(v.meshGroupWidth):1.0f;
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),&params);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,meshMode?meshPrepare:prepare); vkCmdDispatch(cmd,1,1,1);
        if(meshMode) {
            barrier(cmd,VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT|VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT|VK_PIPELINE_STAGE_HOST_BIT,
                    VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_HOST_READ_BIT);
        } else {
        barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,emit);
        vkCmdDispatchIndirect(cmd,dispatch.buffer,0);
        barrier(cmd,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT|VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT|VK_PIPELINE_STAGE_HOST_BIT,
                VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_HOST_READ_BIT);
        }
        }
        if(queries) vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,1);
        VkClearValue clear[2]{};
        if(paperCamera) clear[0].color={{1,1,1,1}}; else clear[0].color={{0.035f,0.045f,0.065f,1}}; clear[1].depthStencil={1,0};
        VkRenderPassBeginInfo rbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rbi.renderPass=v.pass; rbi.framebuffer=v.frames[image]; rbi.renderArea.extent=v.extent;
        rbi.clearValueCount=2; rbi.pClearValues=clear;
        vkCmdBeginRenderPass(cmd,&rbi,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,tessMode?v.tessGraphics:meshMode?v.meshGraphics:v.graphics);
        if(!tessMode && !meshMode) {
            VkDeviceSize offset=0; vkCmdBindVertexBuffers(cmd,0,1,&vertices.buffer,&offset);
        }
        std::array<float,20> cameraData{}; std::copy(mat.begin(),mat.end(),cameraData.begin());
        cameraData[16]=eye.x; cameraData[17]=eye.y; cameraData[18]=eye.z; cameraData[19]=float(flags|(tessMode?8:0));
        if(primitiveQuery && tessMode) vkCmdBeginQuery(cmd,primitiveQuery,0,0);
        if(tessMode) {
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,v.tessLayout,0,1,&set,0,nullptr);
            vkCmdPushConstants(cmd,v.tessLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,0,80,cameraData.data());
            vkCmdDraw(cmd,n*16,1,0,0);
        } else if(meshMode) {
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,v.meshLayout,0,1,&set,0,nullptr);
            vkCmdPushConstants(cmd,v.meshLayout,VK_SHADER_STAGE_MESH_BIT_EXT|VK_SHADER_STAGE_FRAGMENT_BIT,0,80,cameraData.data());
            v.drawMesh(cmd,args.buffer,0,1,sizeof(VkDrawMeshTasksIndirectCommandEXT));
        } else {
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,v.graphicsLayout,0,1,&set,0,nullptr);
            vkCmdPushConstants(cmd,v.graphicsLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,80,cameraData.data());
            vkCmdDrawIndirect(cmd,args.buffer,0,1,sizeof(VkDrawIndirectCommand));
        }
        if(primitiveQuery && tessMode) vkCmdEndQuery(cmd,primitiveQuery,0);
#ifdef BEZIER_IMGUI
        if(!headless) ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),cmd);
#endif
        vkCmdEndRenderPass(cmd);
        if(queries) vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,2);
        if(capture) {
            VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            ib.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; ib.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
            ib.oldLayout=headless?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; ib.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            ib.srcQueueFamilyIndex=ib.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            ib.image=v.images[image]; ib.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,
                                 0,nullptr,0,nullptr,1,&ib);
            VkBufferImageCopy copy{}; copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
            copy.imageExtent={v.extent.width,v.extent.height,1};
            vkCmdCopyImageToBuffer(cmd,v.images[image],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,shot.buffer,1,&copy);
            ib.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT; ib.dstAccessMask=0;
            ib.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; ib.newLayout=headless?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,
                                 0,nullptr,0,nullptr,1,&ib);
            VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
        }
        check(vkEndCommandBuffer(cmd));
        VkPipelineStageFlags wait=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        if(!headless) {si.waitSemaphoreCount=1; si.pWaitSemaphores=&available; si.pWaitDstStageMask=&wait;}
        si.commandBufferCount=1; si.pCommandBuffers=&cmd; if(!headless) {si.signalSemaphoreCount=1; si.pSignalSemaphores=&finished;}
        check(vkQueueSubmit(ctx.queue,1,&si,VK_NULL_HANDLE));
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount=1; pi.pWaitSemaphores=&finished; pi.swapchainCount=1; pi.pSwapchains=&v.swap; pi.pImageIndices=&image;
        VkResult pr=VK_SUCCESS; if(!headless) pr=vkQueuePresentKHR(ctx.queue,&pi);
        check(vkQueueWaitIdle(ctx.queue));
        double frameCompute=0, frameGraphics=0;
        if(queries) {
            uint64_t ts[3]{};
            check(vkGetQueryPoolResults(d,queries,0,3,sizeof(ts),ts,sizeof(uint64_t),
                                        VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT));
            uint64_t mask=timestampBits>=64?UINT64_MAX:((uint64_t(1)<<timestampBits)-1);
            double ms=ctx.props.limits.timestampPeriod/1000000.0;
            frameCompute=double((ts[1]-ts[0])&mask)*ms;
            frameGraphics=double((ts[2]-ts[1])&mask)*ms;
            computeMs+=frameCompute; graphicsMs+=frameGraphics;
        }
        uint64_t tessTriangles=0;
        if(primitiveQuery && tessMode)
            check(vkGetQueryPoolResults(d,primitiveQuery,0,1,sizeof(tessTriangles),&tessTriangles,
                                       sizeof(tessTriangles),VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT));
        auto counters=static_cast<const uint32_t*>(counter.data);
        if(stats.is_open()) {
            stats<<framesRendered<<","<<(tessMode?"tess":meshMode?"mesh":"indirect")<<",";
            if(queries) stats<<frameCompute<<","<<frameGraphics; else stats<<",";
            stats<<",";
            if(!tessMode) stats<<counters[0]<<","<<counters[2]<<","<<(uint64_t(counters[0])*2+counters[2])<<","<<counters[3]<<","<<counters[1];
            else {
                stats<<",,";
                if(primitiveQuery) stats<<tessTriangles;
                stats<<",,";
            }
            stats<<"\n";
        }
        if(static_cast<uint32_t*>(counter.data)[1]) {
            if(headless) throw std::runtime_error("Leaf capacity exceeded at frame "+std::to_string(framesRendered)+
                "; fixed-tolerance headless result invalid (capacity "+std::to_string(cap)+")");
            tol=std::min(1000000.0f,tol*2);
            std::cerr<<"Leaf capacity reached; increasing tolerance to "<<tol<<"\n";
        }
        if(capture) {
            std::string name=headless?output:"bezier-"+std::to_string(framesRendered)+".ppm";
            std::ofstream f(name,std::ios::binary);
            f<<"P6\n"<<v.extent.width<<" "<<v.extent.height<<"\n255\n";
            auto bytes=static_cast<const unsigned char*>(shot.data);
            bool bgra=v.colorFormat==VK_FORMAT_B8G8R8A8_SRGB || v.colorFormat==VK_FORMAT_B8G8R8A8_UNORM;
            for(size_t i=0;i<size_t(v.extent.width)*v.extent.height;i++) {
                char rgb[3]={char(bytes[4*i+(bgra?2:0)]),char(bytes[4*i+1]),char(bytes[4*i+(bgra?0:2)])};
                f.write(rgb,3);
            }
            f.close();
            if(!f) throw std::runtime_error("Cannot write image "+name);
            std::cout<<"Screenshot "<<name<<"\n";
        }
        framesRendered++;
        if(frameLimit>0 && framesRendered>=frameLimit) break;
        if(pr==VK_ERROR_OUT_OF_DATE_KHR || pr==VK_SUBOPTIMAL_KHR || acq==VK_SUBOPTIMAL_KHR) {
            v.destroySwap(); v.createSwap();
        } else check(pr);
    }
    if(frameLimit>0) {
        double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"Frames: "<<framesRendered<<" elapsed seconds: "<<seconds<<"\n";
    }
    auto stat=static_cast<const uint32_t*>(counter.data);
    std::cout<<"BENCHMARK mode="<<(tessMode?"tess":meshMode?"mesh":"indirect")
             <<" frames="<<framesRendered<<" leaves="<<stat[0]<<" wedges="<<stat[2]
             <<" depth="<<stat[3]<<" compute_ms="<<computeMs/std::max(1,framesRendered)
             <<" graphics_ms="<<graphicsMs/std::max(1,framesRendered)<<"\n";
    if(primitiveQuery) vkDestroyQueryPool(d,primitiveQuery,nullptr);
    if(queries) {
        std::cout<<"Average GPU compute ms: "<<computeMs/std::max(1,framesRendered)
                 <<", graphics ms: "<<graphicsMs/std::max(1,framesRendered)<<"\n";
        vkDestroyQueryPool(d,queries,nullptr);
    }
#ifdef BEZIER_IMGUI
    // Panel owns device resources and is shut down before the viewer is destroyed.
#endif
    vkDestroySemaphore(d,finished,nullptr); vkDestroySemaphore(d,available,nullptr);
    vkDestroyCommandPool(d,cp,nullptr);
    if(meshPrepare) vkDestroyPipeline(d,meshPrepare,nullptr);
    vkDestroyPipeline(d,emit,nullptr); vkDestroyPipeline(d,prepare,nullptr);
    vkDestroyPipeline(d,queuePrepare,nullptr); vkDestroyPipeline(d,classify,nullptr);
    vkDestroyDescriptorPool(d,pool,nullptr); vkDestroyPipelineLayout(d,layout,nullptr); vkDestroyDescriptorSetLayout(d,sl,nullptr);
    return 0;
}
int main(int argc,char** argv) try {
    if(argc<2) {
        std::cerr<<"Usage: bezier_view input.obj [--frames N] [--mode indirect|tess|mesh] [--epsilon E] [--lambda L] [--camera N] [--headless output.ppm] [--width W] [--height H] [--stats file.csv] [--orbit-frames N]\n";
        return 1;
    }
    int frames=0,cameraIndex=0; bool tess=false, mesh=false; float epsilon=1,lambda=.5f;
    std::string output,statsPath; bool paperCamera=false,reference=false; int orbitFrames=0; uint32_t width=1280,height=800;
    for(int i=2;i<argc;i+=2) {
        if(i+1>=argc) throw std::runtime_error("Missing option value");
        std::string key=argv[i],value=argv[i+1];
        if(key=="--frames") {frames=std::stoi(value);if(frames<=0) throw std::runtime_error("Invalid frame count");}
        else if(key=="--mode") {
            if(value!="tess" && value!="indirect" && value!="mesh") throw std::runtime_error("Invalid mode");
            tess=value=="tess"; mesh=value=="mesh";
        }
        else if(key=="--epsilon") epsilon=std::stof(value);
        else if(key=="--lambda") lambda=std::stof(value);
        else if(key=="--camera") cameraIndex=std::stoi(value);
        else if(key=="--headless") output=value;
        else if(key=="--stats") statsPath=value;
        else if(key=="--paper-camera") paperCamera=std::stoi(value)!=0;
        else if(key=="--reference") reference=std::stoi(value)!=0;
        else if(key=="--orbit-frames") {orbitFrames=std::stoi(value);if(orbitFrames<=0) throw std::runtime_error("Invalid orbit length");}
        else if(key=="--width" || key=="--height") {
            int n=std::stoi(value);if(n<1 || n>8192) throw std::runtime_error("Invalid image dimension");
            if(key=="--width") width=uint32_t(n);else height=uint32_t(n);
        }
        else throw std::runtime_error("Unknown option "+key);
    }
    return runViewer(argv[1],frames,tess,mesh,epsilon,lambda,cameraIndex,output,width,height,statsPath,orbitFrames,paperCamera,reference);
} catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
