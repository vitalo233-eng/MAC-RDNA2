/* SPDX-License-Identifier: MIT */
/*
 * mtlfmtbench.m - Metal 3 pixel format tiling (64KB_R_X vs LINEAR) and
 * VRAM + GTT memory scaling verifier for AMD Radeon 680M (Rembrandt).
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <mach/mach_time.h>
#include <stdio.h>

static double nowMs(void)
{
    static mach_timebase_info_data_t tb = {0};
    if (!tb.denom) { mach_timebase_info(&tb); }
    return (double)mach_absolute_time() * tb.numer / tb.denom / 1e6;
}

static NSString *const kShaderSrc = @
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"kernel void transpose_4tap(texture2d<float, access::sample> t [[texture(0)]],\n"
"                           device float4 *out [[buffer(0)]], uint2 gid [[thread_position_in_grid]]) {\n"
"  uint w = t.get_width(), h = t.get_height();\n"
"  if (gid.x >= w || gid.y >= h) return;\n"
"  constexpr sampler s(coord::pixel, filter::nearest, address::clamp_to_edge);\n"
"  float4 a = t.sample(s, float2(float(gid.y) + 0.5, float(gid.x) + 0.5));\n"
"  float4 b = t.sample(s, float2(float((gid.y + 37) & (h-1)) + 0.5, float((gid.x + 19) & (w-1)) + 0.5));\n"
"  float4 c = t.sample(s, float2(float((gid.y + 113) & (h-1)) + 0.5, float((gid.x + 71) & (w-1)) + 0.5));\n"
"  float4 d = t.sample(s, float2(float((gid.y + 251) & (h-1)) + 0.5, float((gid.x + 149) & (w-1)) + 0.5));\n"
"  float4 sum = a + b + c + d;\n"
"  if (sum.x < -100.0) out[gid.y * w + gid.x] = sum;\n"
"}\n"
"kernel void buf_fill(device uint *b [[buffer(0)]], constant uint &seed [[buffer(1)]], uint gid [[thread_position_in_grid]]) {\n"
"  b[gid] = gid ^ seed;\n"
"}\n"
"kernel void buf_check(device const uint *b [[buffer(0)]], constant uint &seed [[buffer(1)]], device atomic_uint *errs [[buffer(2)]], uint gid [[thread_position_in_grid]]) {\n"
"  if (b[gid] != (gid ^ seed)) atomic_fetch_add_explicit(errs, 1u, memory_order_relaxed);\n"
"}\n";

static double testFmt(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLComputePipelineState> pso,
                      const char *name, MTLPixelFormat fmt, int bpp,
                      MTLStorageMode mode, MTLTextureUsage usage)
{
    const int N = 2048;
    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                                                  width:N height:N mipmapped:NO];
    td.storageMode = mode;
    td.usage = usage;
    id<MTLTexture> tex = [dev newTextureWithDescriptor:td];
    id<MTLBuffer> outBuf = [dev newBufferWithLength:64 options:MTLResourceStorageModeShared];
    const int iters = 12;
    double t0 = 0;
    for (int i = -3; i < iters; i++) {
        if (i == 0) { t0 = nowMs(); }
        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLComputeCommandEncoder> e = [cb computeCommandEncoder];
        [e setComputePipelineState:pso];
        [e setTexture:tex atIndex:0];
        [e setBuffer:outBuf offset:0 atIndex:0];
        [e dispatchThreads:MTLSizeMake(N, N, 1) threadsPerThreadgroup:MTLSizeMake(16, 16, 1)];
        [e endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
    }
    double avgMs = (nowMs() - t0) / iters;
    double gbps = (4.0 * (double)N * N * bpp) / (avgMs * 1e6);
    printf("  %-20s %-18s  %6.2f ms  %6.1f GB/s\n", name,
           mode == MTLStorageModePrivate ? "Private(64KB_R_X)" : "Managed(LINEAR)", avgMs, gbps);
    return gbps;
}

int main(void)
{
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> q = [dev newCommandQueue];
        NSError *err = nil;
        id<MTLLibrary> lib = [dev newLibraryWithSource:kShaderSrc options:nil error:&err];
        if (!lib) { fprintf(stderr, "Shader error: %s\n", [[err description] UTF8String]); return 1; }
        id<MTLComputePipelineState> trPso  = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"transpose_4tap"] error:&err];
        id<MTLComputePipelineState> bFill  = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"buf_fill"] error:&err];
        id<MTLComputePipelineState> bCheck = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"buf_check"] error:&err];

        printf("Metal 3 Format Tiling & GTT Memory Scaling (%s)\n", [[dev name] UTF8String]);
        printf("=== 1. 4-tap Transposed 2048x2048 Bandwidth ===\n");
        testFmt(dev, q, trPso, "BGRA8Unorm",      MTLPixelFormatBGRA8Unorm,      4, MTLStorageModeManaged, MTLTextureUsageShaderRead);
        testFmt(dev, q, trPso, "BGRA8Unorm",      MTLPixelFormatBGRA8Unorm,      4, MTLStorageModePrivate, MTLTextureUsageShaderRead);
        testFmt(dev, q, trPso, "BGRA8Unorm_sRGB", MTLPixelFormatBGRA8Unorm_sRGB, 4, MTLStorageModePrivate, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
        testFmt(dev, q, trPso, "RGB10A2Unorm",    MTLPixelFormatRGB10A2Unorm,    4, MTLStorageModePrivate, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
        testFmt(dev, q, trPso, "RG11B10Float",    MTLPixelFormatRG11B10Float,    4, MTLStorageModePrivate, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
        testFmt(dev, q, trPso, "RGBA16Float",     MTLPixelFormatRGBA16Float,     8, MTLStorageModeManaged, MTLTextureUsageShaderRead);
        testFmt(dev, q, trPso, "RGBA16Float",     MTLPixelFormatRGBA16Float,     8, MTLStorageModePrivate, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
        testFmt(dev, q, trPso, "RGBA32Float",     MTLPixelFormatRGBA32Float,    16, MTLStorageModeManaged, MTLTextureUsageShaderRead);
        testFmt(dev, q, trPso, "RGBA32Float",     MTLPixelFormatRGBA32Float,    16, MTLStorageModePrivate, MTLTextureUsageShaderRead);
        testFmt(dev, q, trPso, "Depth32Float",    MTLPixelFormatDepth32Float,    4, MTLStorageModePrivate, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);

        printf("=== 2. VRAM + GTT Scaling (up to 4 GB GPU-verified) ===\n");
        printf("  recommendedMaxWorkingSetSize = %llu MB\n",
               (unsigned long long)(dev.recommendedMaxWorkingSetSize >> 20));
        NSMutableArray *bufs = [NSMutableArray array];
        id<MTLBuffer> errBuf = [dev newBufferWithLength:4 options:MTLResourceStorageModeShared];
        const size_t chunkBytes = 512ull << 20;
        const uint32_t elems = (uint32_t)(chunkBytes / 4);
        int okChunks = 0;
        for (int i = 0; i < 8; i++) {
            id<MTLBuffer> b = [dev newBufferWithLength:chunkBytes options:MTLResourceStorageModePrivate];
            if (!b) { break; }
            [bufs addObject:b];
            *(uint32_t *)errBuf.contents = 0;
            uint32_t seed = 0x5A000000u + (uint32_t)i * 0x10101u;
            id<MTLCommandBuffer> cb = [q commandBuffer];
            id<MTLComputeCommandEncoder> e = [cb computeCommandEncoder];
            [e setComputePipelineState:bFill];
            [e setBuffer:b offset:0 atIndex:0];
            [e setBytes:&seed length:4 atIndex:1];
            [e dispatchThreads:MTLSizeMake(elems, 1, 1) threadsPerThreadgroup:MTLSizeMake(256, 1, 1)];
            [e setComputePipelineState:bCheck];
            [e setBuffer:b offset:0 atIndex:0];
            [e setBytes:&seed length:4 atIndex:1];
            [e setBuffer:errBuf offset:0 atIndex:2];
            [e dispatchThreads:MTLSizeMake(elems, 1, 1) threadsPerThreadgroup:MTLSizeMake(256, 1, 1)];
            [e endEncoding];
            [cb commit];
            [cb waitUntilCompleted];
            uint32_t errs = *(uint32_t *)errBuf.contents;
            printf("  %4d MB (currentAllocated=%4llu MB): status=%ld errs=%u\n",
                   (i + 1) * 512, (unsigned long long)(dev.currentAllocatedSize >> 20),
                   (long)cb.status, errs);
            if (cb.status != MTLCommandBufferStatusCompleted || errs != 0) { break; }
            okChunks++;
        }
        [bufs removeAllObjects];
        return okChunks == 8 ? 0 : 1;
    }
}
