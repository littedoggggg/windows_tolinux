#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

static void check(VkResult r) {
    if(r != VK_SUCCESS) throw std::runtime_error("Vulkan error " + std::to_string(r));
}
using Vec = std::array<float,4>;
struct Params {
    uint32_t patches, capacity, depth;
    float tolerance;
    Vec eye;
};
static_assert(sizeof(Params)==32);
struct Buffer {
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* data{};
    VkDeviceSize size{};
};
struct Context {
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    uint32_t family{};
    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceMemoryProperties memoryProps{};
    std::vector<Buffer> buffers;
    ~Context() {
        if(device) {
            vkDeviceWaitIdle(device);
            for(auto b: buffers) {
                if(b.data) vkUnmapMemory(device,b.memory);
                if(b.buffer) vkDestroyBuffer(device,b.buffer,nullptr);
                if(b.memory) vkFreeMemory(device,b.memory,nullptr);
            }
            vkDestroyDevice(device,nullptr);
        }
        if(instance) vkDestroyInstance(instance,nullptr);
    }
    void init() {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="Bezier Vulkan"; app.apiVersion=VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ci.pApplicationInfo=&app;
        check(vkCreateInstance(&ci,nullptr,&instance));
        uint32_t n=0; check(vkEnumeratePhysicalDevices(instance,&n,nullptr));
        std::vector<VkPhysicalDevice> devices(n);
        check(vkEnumeratePhysicalDevices(instance,&n,devices.data()));
        int best=-1;
        for(auto d:devices) {
            VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(d,&p);
            uint32_t qn=0; vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,nullptr);
            std::vector<VkQueueFamilyProperties> qs(qn);
            vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,qs.data());
            for(uint32_t i=0;i<qn;i++) if(qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
                int score=p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 :
                          p.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1 : 0;
                if(score>best) { best=score; physical=d; family=i; props=p; }
                break;
            }
        }
        if(best<0) throw std::runtime_error("No Vulkan compute device");
        vkGetPhysicalDeviceMemoryProperties(physical,&memoryProps);
        float priority=1;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex=family; qi.queueCount=1; qi.pQueuePriorities=&priority;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.queueCreateInfoCount=1; di.pQueueCreateInfos=&qi;
        check(vkCreateDevice(physical,&di,nullptr,&device));
        vkGetDeviceQueue(device,family,0,&queue);
        std::cout << "Vulkan device: " << props.deviceName << "\n";
    }
    Buffer make(VkDeviceSize size, VkBufferUsageFlags usage) {
        if(size>props.limits.maxStorageBufferRange) throw std::runtime_error("Buffer exceeds maxStorageBufferRange");
        buffers.push_back({});
        Buffer& b=buffers.back(); b.size=size;
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size=size; ci.usage=usage; ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(device,&ci,nullptr,&b.buffer));
        VkMemoryRequirements req; vkGetBufferMemoryRequirements(device,b.buffer,&req);
        uint32_t i=0;
        auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for(;i<memoryProps.memoryTypeCount;i++)
            if((req.memoryTypeBits & (1u<<i)) && (memoryProps.memoryTypes[i].propertyFlags & flags)==flags) break;
        if(i==memoryProps.memoryTypeCount) throw std::runtime_error("No coherent host memory");
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size; ai.memoryTypeIndex=i;
        check(vkAllocateMemory(device,&ai,nullptr,&b.memory));
        check(vkBindBufferMemory(device,b.buffer,b.memory,0));
        check(vkMapMemory(device,b.memory,0,size,0,&b.data));
        return b;
    }
};
static std::vector<uint32_t> readSpv(const std::string& name) {
    std::ifstream f(std::string(SHADER_DIR)+"/"+name+".spv",std::ios::binary|std::ios::ate);
    if(!f) throw std::runtime_error("Cannot open shader "+name);
    auto size=f.tellg();
    if(size<=0 || size%4) throw std::runtime_error("Invalid SPIR-V");
    std::vector<uint32_t> code(size_t(size)/4);
    f.seekg(0); f.read(reinterpret_cast<char*>(code.data()),size);
    if(!f) throw std::runtime_error("Cannot read SPIR-V");
    return code;
}
static VkPipeline pipeline(VkDevice d,VkPipelineLayout layout,const std::string& name) {
    auto code=readSpv(name);
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize=code.size()*4; mi.pCode=code.data();
    VkShaderModule module; check(vkCreateShaderModule(d,&mi,nullptr,&module));
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module=module; ci.stage.pName="main";
    ci.layout=layout;
    VkPipeline result{};
    auto r=vkCreateComputePipelines(d,VK_NULL_HANDLE,1,&ci,nullptr,&result);
    vkDestroyShaderModule(d,module,nullptr); check(r); return result;
}
static void barrier(VkCommandBuffer cmd,VkPipelineStageFlags dst,VkAccessFlags access) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask=access;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,dst,0,1,&b,0,nullptr,0,nullptr);
}
int main(int argc,char** argv) try {
    if(argc<3 || argc>6) {
        std::cerr << "Usage: bezier_vk input.obj output.obj [tolerance=0.01] [maxDepth=5] [capacity=1000000]\n";
        return 1;
    }
    float tolerance=argc>3?std::stof(argv[3]):0.01f;
    int depth=argc>4?std::stoi(argv[4]):5;
    unsigned long cap=argc>5?std::stoul(argv[5]):1000000;
    if(!std::isfinite(tolerance) || tolerance<=0 || depth<0 || depth>8 || cap==0 || cap>4000000)
        throw std::runtime_error("Invalid tolerance, depth (0..8), or capacity (1..4000000)");
    std::ifstream in(argv[1]); if(!in) throw std::runtime_error("Cannot open input");
    std::vector<Vec> points;
    std::string line;
    while(std::getline(in,line)) if(line.rfind("v ",0)==0) {
        Vec v{0,0,0,1};
        if(sscanf(line.c_str(),"v %f %f %f",&v[0],&v[1],&v[2])!=3)
            throw std::runtime_error("Invalid vertex");
        points.push_back(v);
    }
    if(points.empty() || points.size()%17) throw std::runtime_error("Expected 17 vertices per patch");
    uint32_t n=uint32_t(points.size()/17);
    // Bound the atomic counter to avoid wraparound.
    if(uint64_t(n)*(1ull<<(2*depth))>UINT32_MAX) throw std::runtime_error("Counter could overflow");
    Vec eye{0,0,0,1};
    for(int k=0;k<3;k++) {
        float lo=points[0][k],hi=lo;
        for(size_t i=0;i<points.size();i++) if(i%17!=16) {
            lo=std::min(lo,points[i][k]); hi=std::max(hi,points[i][k]);
        }
        eye[k]=(lo+hi)*0.5f;
        if(k==2) {
            float extent=0;
            for(auto p:points) extent=std::max(extent,std::abs(p[k]-eye[k]));
            eye[k]+=std::max(1.0f,extent*3.0f);
        }
    }
    Context ctx; ctx.init();
    auto d=ctx.device;
    if((uint64_t(n)+63)/64>ctx.props.limits.maxComputeWorkGroupCount[0] ||
       (cap+63)/64>ctx.props.limits.maxComputeWorkGroupCount[0])
        throw std::runtime_error("Dispatch exceeds device limit");
    auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    Buffer p=ctx.make(points.size()*sizeof(Vec),storage);
    Buffer cells=ctx.make(cap*16,storage);
    Buffer counter=ctx.make(8,storage);
    Buffer args=ctx.make(12,storage|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
    Buffer out=ctx.make(cap*6*sizeof(Vec),storage);
    memcpy(p.data,points.data(),points.size()*sizeof(Vec));
    memset(counter.data,0,8);
    std::array<Buffer,5> bs{p,cells,counter,args,out};
    std::array<VkDescriptorSetLayoutBinding,5> bindings{};
    for(uint32_t i=0;i<5;i++) {
        bindings[i].binding=i; bindings[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].descriptorCount=1; bindings[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount=5; li.pBindings=bindings.data();
    VkDescriptorSetLayout sl; check(vkCreateDescriptorSetLayout(d,&li,nullptr,&sl));
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Params)};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount=1; pli.pSetLayouts=&sl; pli.pushConstantRangeCount=1; pli.pPushConstantRanges=&range;
    VkPipelineLayout layout; check(vkCreatePipelineLayout(d,&pli,nullptr,&layout));
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,5};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets=1; dpi.poolSizeCount=1; dpi.pPoolSizes=&ps;
    VkDescriptorPool pool; check(vkCreateDescriptorPool(d,&dpi,nullptr,&pool));
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool=pool; dai.descriptorSetCount=1; dai.pSetLayouts=&sl;
    VkDescriptorSet set; check(vkAllocateDescriptorSets(d,&dai,&set));
    std::array<VkDescriptorBufferInfo,5> infos{};
    std::array<VkWriteDescriptorSet,5> writes{};
    for(uint32_t i=0;i<5;i++) {
        infos[i]={bs[i].buffer,0,bs[i].size};
        writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet=set; writes[i].dstBinding=i; writes[i].descriptorCount=1;
        writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[i].pBufferInfo=&infos[i];
    }
    vkUpdateDescriptorSets(d,5,writes.data(),0,nullptr);
    VkPipeline classify=pipeline(d,layout,"classify"), prepare=pipeline(d,layout,"prepare"), emit=pipeline(d,layout,"emit");
    VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.queueFamilyIndex=ctx.family;
    VkCommandPool cp; check(vkCreateCommandPool(d,&cpi,nullptr,&cp));
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool=cp; cai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount=1;
    VkCommandBuffer cmd; check(vkAllocateCommandBuffers(d,&cai,&cmd));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    check(vkBeginCommandBuffer(cmd,&bi));
    Params params{n,uint32_t(cap),uint32_t(depth),tolerance,eye};
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
    vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),&params);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,classify);
    vkCmdDispatch(cmd,(n+63)/64,1,1);
    barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,prepare);
    vkCmdDispatch(cmd,1,1,1);
    barrier(cmd,VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_SHADER_READ_BIT);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,emit);
    vkCmdDispatchIndirect(cmd,args.buffer,0);
    barrier(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_HOST_READ_BIT);
    check(vkEndCommandBuffer(cmd));
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount=1; si.pCommandBuffers=&cmd;
    check(vkQueueSubmit(ctx.queue,1,&si,VK_NULL_HANDLE)); check(vkQueueWaitIdle(ctx.queue));
    auto counts=static_cast<uint32_t*>(counter.data);
    if(counts[1] || counts[0]>cap) throw std::runtime_error("Cell capacity exceeded; increase capacity or tolerance");
    std::ofstream file(argv[2]); if(!file) throw std::runtime_error("Cannot open output");
    auto vertices=static_cast<const Vec*>(out.data);
    size_t total=size_t(counts[0])*6;
    for(size_t i=0;i<total;i++) file<<"v "<<vertices[i][0]<<" "<<vertices[i][1]<<" "<<vertices[i][2]<<"\n";
    for(size_t i=0;i<total;i+=3) file<<"f "<<i+1<<" "<<i+2<<" "<<i+3<<"\n";
    file.close(); if(!file) throw std::runtime_error("Output write failed");
    std::cout<<counts[0]<<" cells, "<<total/3<<" triangles\n";
    vkDestroyCommandPool(d,cp,nullptr);
    vkDestroyPipeline(d,emit,nullptr); vkDestroyPipeline(d,prepare,nullptr); vkDestroyPipeline(d,classify,nullptr);
    vkDestroyDescriptorPool(d,pool,nullptr); vkDestroyPipelineLayout(d,layout,nullptr);
    vkDestroyDescriptorSetLayout(d,sl,nullptr);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<"\n"; return 1;
}

