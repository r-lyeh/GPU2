#!/usr/bin/env python3
"""cycles.py FILE.frag|.comp|.vert ..: what each shader costs on an Intel UHD 630, by Mesa's compiler. No hardware needed: Linux, python3 with `pip install vulkan`, glslangValidator, Mesa's Intel Vulkan driver.
Mesa's sources give the stand-in for the kernel's driver: meson setup b -Dtools=intel,drm-shim -Dvulkan-drivers= -Dgallium-drivers= -Dintel-elk=false (and glx, egl, gbm, llvm off); ninja -C b src/intel/tools/libintel_noop_drm_shim.so
  INTEL_STUB_GPU_PLATFORM=cfl LD_PRELOAD=.../libintel_noop_drm_shim.so VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/intel_icd.json python3 tools/cycles.py shaders/terrain.frag
One shader a start. Instructions count every branch, taken or not. Windows' driver has a compiler of its own: these numbers say which of two versions is the cheaper, not how many milliseconds it takes.
SIMD: pixels at once (8: too many registers for 16). sends: looks into textures and the like. spills: values that found no register: bad."""
import sys, os, subprocess, struct, tempfile
import vulkan as vk
from vulkan import ffi
def spv(path, defs):
    st = {'.frag':'frag','.vert':'vert','.comp':'comp'}[os.path.splitext(path)[1]]; o = tempfile.mktemp('.spv')
    r = subprocess.run(['glslangValidator','-V','-I'+os.path.dirname(os.path.abspath(path)),'-S',st,path,'-o',o]+['-D'+d for d in defs],capture_output=True,text=True)
    if r.returncode: print(r.stdout[:1500]); sys.exit(1)
    b = open(o,'rb').read(); os.remove(o); return st, b
def reflect(b):
    w = struct.unpack('<%dI'%(len(b)//4), b); i = 5; dec = {}; ty = {}; var = []
    while i < len(w):
        op, n = w[i]&0xffff, w[i]>>16; a = w[i+1:i+n]
        if op == 71 and a[1] in (33,34,3,2): dec.setdefault(a[0],{})[a[1]] = a[2] if len(a)>2 else 1
        elif op in (25,27,28,29,30,32,26): ty[a[0]] = (op,)+a[1:]
        elif op == 59: var.append((a[0],a[1],a[2]))
        i += n
    out = []; T = vk
    for t,v,sc in var:
        d = dec.get(v,{})
        if 33 not in d: continue
        p = ty[ty[t][2]]; cnt = 1; k = p[0]
        if k == 28: p = ty[p[1]]; k = p[0]
        if sc == 12: kind = vk.VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
        elif k == 27: kind = vk.VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
        elif k == 25: kind = vk.VK_DESCRIPTOR_TYPE_STORAGE_IMAGE if p[6] == 2 else vk.VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
        else: kind = vk.VK_DESCRIPTOR_TYPE_STORAGE_BUFFER if 3 in dec.get(ty[t][2],{}) else vk.VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
        out.append((d.get(34,0), d[33], kind))
    return out
class G:
    def __init__(s):
        s.i = vk.vkCreateInstance(vk.VkInstanceCreateInfo(pApplicationInfo=vk.VkApplicationInfo(apiVersion=vk.VK_MAKE_VERSION(1,2,0))),None); s.p = vk.vkEnumeratePhysicalDevices(s.i)[0]
        f = vk.VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR(pipelineExecutableInfo=1)
        g = vk.VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT(pNext=f, graphicsPipelineLibrary=1); feat = vk.vkGetPhysicalDeviceFeatures(s.p)
        s.d = vk.vkCreateDevice(s.p, vk.VkDeviceCreateInfo(pNext=g, pQueueCreateInfos=[vk.VkDeviceQueueCreateInfo(queueFamilyIndex=0,pQueuePriorities=[1.0])], ppEnabledExtensionNames=['VK_KHR_pipeline_executable_properties','VK_KHR_pipeline_library','VK_EXT_graphics_pipeline_library'], pEnabledFeatures=feat), None)
        A = lambda n: vk.vkGetDeviceProcAddr(s.d, n); s.props = A('vkGetPipelineExecutablePropertiesKHR'); s.stats = A('vkGetPipelineExecutableStatisticsKHR')
    def run(s, st, b, ntarget=4):
        sets = {}
        for a,q,k in reflect(b): sets.setdefault(a,{})[q] = k
        S = dict(frag=vk.VK_SHADER_STAGE_FRAGMENT_BIT, vert=vk.VK_SHADER_STAGE_VERTEX_BIT, comp=vk.VK_SHADER_STAGE_COMPUTE_BIT)[st]; L = []
        for a in range(max(sets,default=-1)+1): L.append(vk.vkCreateDescriptorSetLayout(s.d, vk.VkDescriptorSetLayoutCreateInfo(pBindings=[vk.VkDescriptorSetLayoutBinding(binding=q,descriptorType=k,descriptorCount=1,stageFlags=S) for q,k in sets.get(a,{}).items()]), None))
        pl = vk.vkCreatePipelineLayout(s.d, vk.VkPipelineLayoutCreateInfo(pSetLayouts=L), None); m = vk.vkCreateShaderModule(s.d, vk.VkShaderModuleCreateInfo(codeSize=len(b),pCode=b), None)
        sg = vk.VkPipelineShaderStageCreateInfo(stage=S,module=m,pName='main'); CAP = 0x8
        if st == 'comp': p = vk.vkCreateComputePipelines(s.d, None, 1, [vk.VkComputePipelineCreateInfo(flags=CAP,stage=sg,layout=pl)], None)[0]
        else:
            F = [vk.VK_FORMAT_R16G16B16A16_SFLOAT]*ntarget; rp = vk.VkPipelineRenderingCreateInfo(pColorAttachmentFormats=F, depthAttachmentFormat=vk.VK_FORMAT_D32_SFLOAT)
            at = [vk.VkAttachmentDescription(format=f,samples=1,loadOp=0,storeOp=0,stencilLoadOp=2,stencilStoreOp=1,initialLayout=0,finalLayout=2) for f in F]+[vk.VkAttachmentDescription(format=vk.VK_FORMAT_D32_SFLOAT,samples=1,loadOp=0,storeOp=0,stencilLoadOp=2,stencilStoreOp=1,initialLayout=0,finalLayout=3)]
            R = vk.vkCreateRenderPass(s.d, vk.VkRenderPassCreateInfo(pAttachments=at,pSubpasses=[vk.VkSubpassDescription(pipelineBindPoint=0,pColorAttachments=[vk.VkAttachmentReference(attachment=i,layout=2) for i in range(ntarget)],pDepthStencilAttachment=vk.VkAttachmentReference(attachment=ntarget,layout=3))]), None)
            lib = vk.VkGraphicsPipelineLibraryCreateInfoEXT(flags=4 if st == 'frag' else 2)
            ms = vk.VkPipelineMultisampleStateCreateInfo(rasterizationSamples=1); ds = vk.VkPipelineDepthStencilStateCreateInfo(depthTestEnable=1,depthWriteEnable=1,depthCompareOp=3)
            vp = vk.VkPipelineViewportStateCreateInfo(viewportCount=1,pViewports=[vk.VkViewport(0,0,320,240,0,1)],scissorCount=1,pScissors=[vk.VkRect2D(vk.VkOffset2D(0,0),vk.VkExtent2D(320,240))]); rs = vk.VkPipelineRasterizationStateCreateInfo(polygonMode=0,cullMode=0,frontFace=0,lineWidth=1.0)
            p = vk.vkCreateGraphicsPipelines(s.d, None, 1, [vk.VkGraphicsPipelineCreateInfo(pNext=lib,flags=CAP|0x800,pStages=[sg],pMultisampleState=ms,pDepthStencilState=ds,pViewportState=vp,pRasterizationState=rs,layout=pl,renderPass=R,subpass=0)], None)[0]
        out = []
        for k,e in enumerate(s.props(s.d, vk.VkPipelineInfoKHR(pipeline=p))):
            q = {}
            for x in s.stats(s.d, vk.VkPipelineExecutableInfoKHR(pipeline=p,executableIndex=k)): q[x.name if isinstance(x.name,str) else ffi.string(x.name).decode()] = x.value.u64
            out.append((e.subgroupSize, q))
        return out
if __name__ == '__main__':
    a = sys.argv[1:]; defs = [x[2:] for x in a if x.startswith('-D')]; g = G()
    print('%-26s %5s %7s %9s %6s %6s %6s %9s'%('shader','SIMD','instr','cycles','loops','sends','spills','cyc/px'))
    for f in a:
        if f.startswith('-D'): continue
        st,b = spv(f, defs)
        for w,q in g.run(st,b): print('%-26s %5d %7d %9d %6d %6d %6d %9.1f'%(os.path.basename(f),w,q.get('Instruction Count',0),q.get('Cycle Count',0),q.get('Loop Count',0),q.get('SEND Count',0),q.get('Spill Count',0)+q.get('Fill Count',0),q.get('Cycle Count',0)/w))
