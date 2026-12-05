/* SPDX-License-Identifier: MIT */
/*
 * vcnbench.m - Comprehensive VCN 3.1.1 VideoToolbox hardware verifier & benchmark.
 *
 * Tests live hardware acceleration on AMD Radeon 680M / Rembrandt VCN 3.1.1:
 *   1. H.264 8-bit HW Decode (1080p & 4K) + Metal Zero-Copy (CVMetalTextureCache)
 *   2. HEVC 8-bit HW Decode (1080p & 4K) + Metal Zero-Copy
 *   3. HEVC Main10 10-bit P010 HDR HW Decode (1080p & 4K) + Metal Zero-Copy
 *   4. H.264 HW Encode (1080p & 4K) + HW->HW round-trip pixel verification
 *   5. 4x Concurrent 4K H.264 HW Decode multi-stream throughput stress test
 */
#import <Foundation/Foundation.h>
#import <VideoToolbox/VideoToolbox.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Metal/Metal.h>
#include <mach/mach_time.h>
#include <math.h>
#include <stdio.h>

static double nowMs(void)
{
    static mach_timebase_info_data_t tb = {0};
    if (!tb.denom) { mach_timebase_info(&tb); }
    return (double)mach_absolute_time() * tb.numer / tb.denom / 1e6;
}

typedef struct {
    NSMutableArray *samples;
    int got;
} EncCtx;

static void encCb(void *ref, void *src, OSStatus st, VTEncodeInfoFlags flags, CMSampleBufferRef sb)
{
    (void)src; (void)flags;
    EncCtx *c = (EncCtx *)ref;
    if (st == noErr && sb && CMSampleBufferGetDataBuffer(sb)) {
        CFRetain(sb);
        [c->samples addObject:(__bridge_transfer id)sb];
        c->got++;
    }
}

typedef struct {
    int got;
    int metalOk;
    id<MTLDevice> dev;
    id<MTLCommandQueue> q;
    id<MTLComputePipelineState> pso;
    CVMetalTextureCacheRef cache;
    double lumaErrSum;
    int expectedLuma;
    int bitDepth;
} DecCtx;

static void decCb(void *ref, void *src, OSStatus st, VTDecodeInfoFlags flags,
                  CVImageBufferRef img, CMTime pts, CMTime dur)
{
    (void)src; (void)flags; (void)pts; (void)dur;
    DecCtx *c = (DecCtx *)ref;
    if (st != noErr || !img) { return; }
    c->got++;

    if (c->cache && c->pso) {
        size_t w = CVPixelBufferGetWidthOfPlane(img, 0);
        size_t h = CVPixelBufferGetHeightOfPlane(img, 0);
        MTLPixelFormat fmt = (c->bitDepth == 10) ? MTLPixelFormatR16Unorm : MTLPixelFormatR8Unorm;
        CVMetalTextureRef cvTex = NULL;
        CVReturn cr = CVMetalTextureCacheCreateTextureFromImage(
            NULL, c->cache, img, NULL, fmt, w, h, 0, &cvTex);
        if (cr == kCVReturnSuccess && cvTex) {
            id<MTLTexture> tex = CVMetalTextureGetTexture(cvTex);
            if (tex) {
                id<MTLBuffer> outBuf = [c->dev newBufferWithLength:sizeof(uint32_t)
                                                            options:MTLResourceStorageModeShared];
                id<MTLCommandBuffer> cb = [c->q commandBuffer];
                id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                [enc setComputePipelineState:c->pso];
                [enc setTexture:tex atIndex:0];
                [enc setBuffer:outBuf offset:0 atIndex:0];
                [enc dispatchThreads:MTLSizeMake(1, 1, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
                [enc endEncoding];
                [cb commit];
                [cb waitUntilCompleted];
                if (cb.status == MTLCommandBufferStatusCompleted) {
                    uint32_t v = *(uint32_t *)outBuf.contents;
                    double gotLuma = (double)v / 257.0;
                    c->lumaErrSum += fabs(gotLuma - (double)c->expectedLuma);
                    c->metalOk++;
                }
            }
            CFRelease(cvTex);
        }
    }
}

static NSArray *encodeStream(int w, int h, int frames, CMVideoCodecType codec,
                             int bitDepth, BOOL requireHW, double *outMs, BOOL *outUsingHW)
{
    EncCtx ec = { [NSMutableArray array], 0 };
    NSMutableDictionary *spec = [NSMutableDictionary dictionary];
    if (requireHW) {
        spec[(__bridge NSString *)kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder] = @YES;
    } else {
        spec[(__bridge NSString *)kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder] = @NO;
    }
    VTCompressionSessionRef s = NULL;
    OSStatus err = VTCompressionSessionCreate(NULL, w, h, codec, (__bridge CFDictionaryRef)spec,
                                              NULL, NULL, encCb, &ec, &s);
    if (err != noErr || !s) {
        return nil;
    }
    if (codec == kCMVideoCodecType_HEVC && bitDepth == 10) {
        VTSessionSetProperty(s, kVTCompressionPropertyKey_ProfileLevel,
                             kVTProfileLevel_HEVC_Main10_AutoLevel);
    }
    VTSessionSetProperty(s, kVTCompressionPropertyKey_RealTime, kCFBooleanFalse);
    VTCompressionSessionPrepareToEncodeFrames(s);

    CFBooleanRef hw = NULL;
    VTSessionCopyProperty(s, kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder, NULL, &hw);
    if (outUsingHW) { *outUsingHW = (hw && CFBooleanGetValue(hw)); }
    if (hw) { CFRelease(hw); }

    OSType pixFmt = (bitDepth == 10)
        ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange
        : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    CVPixelBufferRef pb = NULL;
    CVPixelBufferCreate(NULL, w, h, pixFmt,
                        (__bridge CFDictionaryRef)@{ (id)kCVPixelBufferIOSurfacePropertiesKey: @{} }, &pb);
    CVPixelBufferLockBaseAddress(pb, 0);
    if (bitDepth == 10) {
        uint16_t *y = (uint16_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
        size_t stride = CVPixelBufferGetBytesPerRowOfPlane(pb, 0) / 2;
        uint16_t yval = (uint16_t)(128u << 8);
        for (int r = 0; r < h; r++) {
            for (int x = 0; x < w; x++) { y[r * stride + x] = yval; }
        }
        uint16_t *uv = (uint16_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
        size_t uvstride = CVPixelBufferGetBytesPerRowOfPlane(pb, 1) / 2;
        for (int r = 0; r < h / 2; r++) {
            for (int x = 0; x < w; x++) { uv[r * uvstride + x] = (uint16_t)(128u << 8); }
        }
    } else {
        uint8_t *y = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
        size_t stride = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
        for (int r = 0; r < h; r++) { memset(y + r * stride, 128, (size_t)w); }
        uint8_t *uv = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
        size_t uvstride = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
        for (int r = 0; r < h / 2; r++) { memset(uv + r * uvstride, 128, (size_t)w); }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);

    double t0 = nowMs();
    for (int i = 0; i < frames; i++) {
        VTCompressionSessionEncodeFrame(s, pb, CMTimeMake(i, 60), CMTimeMake(1, 60), NULL, NULL, NULL);
    }
    VTCompressionSessionCompleteFrames(s, kCMTimeInvalid);
    if (outMs) { *outMs = nowMs() - t0; }

    CVPixelBufferRelease(pb);
    VTCompressionSessionInvalidate(s);
    CFRelease(s);
    return ec.samples;
}

static int runDecode(const char *label, NSArray *samples, int bitDepth,
                     id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLComputePipelineState> pso,
                     CVMetalTextureCacheRef cache)
{
    if (!samples.count) {
        printf("  %-36s SKIP (no input)\n", label);
        return 1;
    }
    CMSampleBufferRef first = (__bridge CMSampleBufferRef)samples[0];
    CMFormatDescriptionRef fmt = CMSampleBufferGetFormatDescription(first);
    OSType outPix = (bitDepth == 10)
        ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange
        : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    NSDictionary *decSpec = @{
        (__bridge NSString *)kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder: @YES
    };
    NSDictionary *dstAttr = @{
        (id)kCVPixelBufferPixelFormatTypeKey: @(outPix),
        (id)kCVPixelBufferMetalCompatibilityKey: @YES,
        (id)kCVPixelBufferIOSurfacePropertiesKey: @{}
    };
    DecCtx dc = { 0, 0, dev, q, pso, cache, 0.0, 128, bitDepth };
    VTDecompressionOutputCallbackRecord cbr = { decCb, &dc };
    VTDecompressionSessionRef ds = NULL;
    OSStatus err = VTDecompressionSessionCreate(NULL, fmt, (__bridge CFDictionaryRef)decSpec,
                                                (__bridge CFDictionaryRef)dstAttr, &cbr, &ds);
    if (err != noErr || !ds) {
        printf("  %-36s FAIL create err=%d\n", label, (int)err);
        return 1;
    }
    CFBooleanRef hw = NULL;
    VTSessionCopyProperty(ds, kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder, NULL, &hw);
    BOOL isHW = (hw && CFBooleanGetValue(hw));
    if (hw) { CFRelease(hw); }

    double t0 = nowMs();
    for (id obj in samples) {
        VTDecompressionSessionDecodeFrame(ds, (__bridge CMSampleBufferRef)obj, 0, NULL, NULL);
    }
    VTDecompressionSessionWaitForAsynchronousFrames(ds);
    double dt = nowMs() - t0;

    double avgErr = (dc.metalOk > 0) ? (dc.lumaErrSum / dc.metalOk) : -1.0;
    printf("  %-36s %2d/%2lu  %6.1f ms  %6.1f fps  HW=%-3s  ZeroCopy=%d/%d  err=%.2f\n",
           label, dc.got, (unsigned long)samples.count, dt,
           dc.got > 0 ? (dc.got * 1000.0 / dt) : 0.0,
           isHW ? "YES" : "NO", dc.metalOk, dc.got, avgErr);
    VTDecompressionSessionInvalidate(ds);
    CFRelease(ds);
    return (isHW && dc.got == (int)samples.count && (!cache || (dc.metalOk == dc.got && avgErr < 3.0))) ? 0 : 1;
}

int main(void)
{
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> q = [dev newCommandQueue];
        NSError *merr = nil;
        NSString *src = @"#include <metal_stdlib>\nusing namespace metal;\n"
                         "kernel void sample_mid(texture2d<float, access::read> t [[texture(0)]], device uint *out [[buffer(0)]]) {\n"
                         "  float4 v = t.read(uint2(t.get_width()/2, t.get_height()/2));\n"
                         "  out[0] = uint(round(v.r * 65535.0));\n"
                         "}\n";
        id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&merr];
        id<MTLComputePipelineState> pso = [dev newComputePipelineStateWithFunction:
            [lib newFunctionWithName:@"sample_mid"] error:&merr];
        CVMetalTextureCacheRef cache = NULL;
        CVMetalTextureCacheCreate(NULL, NULL, dev, NULL, &cache);

        int fails = 0;
        double encMs = 0.0;
        BOOL encHW = NO;

        printf("VCN 3.1.1 Hardware Video Benchmark (%s)\n", [[dev name] UTF8String]);
        printf("-------------------------------------------------------------------------------------\n");

        NSArray *h264_1080 = encodeStream(1920, 1080, 60, kCMVideoCodecType_H264, 8, YES, &encMs, &encHW);
        printf("  %-36s %2lu/60  %6.1f ms  %6.1f fps  HW=%-3s\n",
               "H.264 8-bit HW Encode 1080p", (unsigned long)h264_1080.count, encMs,
               h264_1080.count * 1000.0 / (encMs > 0 ? encMs : 1.0), encHW ? "YES" : "NO");
        if (!encHW || h264_1080.count != 60) { fails++; }

        NSArray *h264_4k = encodeStream(3840, 2160, 30, kCMVideoCodecType_H264, 8, YES, &encMs, &encHW);
        printf("  %-36s %2lu/30  %6.1f ms  %6.1f fps  HW=%-3s\n",
               "H.264 8-bit HW Encode 4K", (unsigned long)h264_4k.count, encMs,
               h264_4k.count * 1000.0 / (encMs > 0 ? encMs : 1.0), encHW ? "YES" : "NO");
        if (!encHW || h264_4k.count != 30) { fails++; }

        NSArray *hevc8_1080  = encodeStream(1920, 1080, 60, kCMVideoCodecType_HEVC, 8, NO, NULL, NULL);
        NSArray *hevc8_4k    = encodeStream(3840, 2160, 30, kCMVideoCodecType_HEVC, 8, NO, NULL, NULL);
        NSArray *hevc10_1080 = encodeStream(1920, 1080, 30, kCMVideoCodecType_HEVC, 10, NO, NULL, NULL);
        NSArray *hevc10_4k   = encodeStream(3840, 2160, 20, kCMVideoCodecType_HEVC, 10, NO, NULL, NULL);

        fails += runDecode("H.264 8-bit HW Decode 1080p",       h264_1080,   8,  dev, q, pso, cache);
        fails += runDecode("H.264 8-bit HW Decode 4K",          h264_4k,     8,  dev, q, pso, cache);
        fails += runDecode("HEVC  8-bit HW Decode 1080p",       hevc8_1080,  8,  dev, q, pso, cache);
        fails += runDecode("HEVC  8-bit HW Decode 4K",          hevc8_4k,    8,  dev, q, pso, cache);
        fails += runDecode("HEVC Main10 10-bit HW Decode 1080p",hevc10_1080, 10, dev, q, pso, cache);
        fails += runDecode("HEVC Main10 10-bit HW Decode 4K",   hevc10_4k,   10, dev, q, pso, cache);

        /* 4x Concurrent 4K H.264 HW Decode */
        if (h264_4k.count == 30) {
            dispatch_group_t grp = dispatch_group_create();
            __block int totalFrames = 0;
            double t0 = nowMs();
            for (int sidx = 0; sidx < 4; sidx++) {
                dispatch_group_async(grp, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                    CMSampleBufferRef first = (__bridge CMSampleBufferRef)h264_4k[0];
                    CMFormatDescriptionRef fmt = CMSampleBufferGetFormatDescription(first);
                    DecCtx dc = { 0, 0, nil, nil, nil, NULL, 0, 128, 8 };
                    VTDecompressionOutputCallbackRecord cbr = { decCb, &dc };
                    VTDecompressionSessionRef ds = NULL;
                    OSStatus e = VTDecompressionSessionCreate(NULL, fmt,
                        (__bridge CFDictionaryRef)@{ (id)kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder: @YES },
                        (__bridge CFDictionaryRef)@{ (id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
                                                     (id)kCVPixelBufferIOSurfacePropertiesKey: @{} },
                        &cbr, &ds);
                    if (e == noErr && ds) {
                        for (id obj in h264_4k) {
                            VTDecompressionSessionDecodeFrame(ds, (__bridge CMSampleBufferRef)obj, 0, NULL, NULL);
                        }
                        VTDecompressionSessionWaitForAsynchronousFrames(ds);
                        VTDecompressionSessionInvalidate(ds);
                        CFRelease(ds);
                        __sync_fetch_and_add(&totalFrames, dc.got);
                    }
                });
            }
            dispatch_group_wait(grp, DISPATCH_TIME_FOREVER);
            double dt = nowMs() - t0;
            printf("  %-36s %3d/120 %6.1f ms  %6.1f fps (%.1f/stream)\n",
                   "4x Concurrent 4K H.264 HW Decode", totalFrames, dt,
                   totalFrames * 1000.0 / dt, (totalFrames * 1000.0 / dt) / 4.0);
            if (totalFrames != 120) { fails++; }
        }

        if (cache) { CFRelease(cache); }
        printf("-------------------------------------------------------------------------------------\n");
        printf("Result: %s (%d failures)\n", fails == 0 ? "PASS" : "FAIL", fails);
        return fails == 0 ? 0 : 1;
    }
}
