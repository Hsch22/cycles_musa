/* SPDX-FileCopyrightText: 2026 MUSA Cycles Adaptation
 * SPDX-License-Identifier: Apache-2.0
 *
 * Minimal CUDA Driver API (libcuda.so.1) -> Moore Threads MUSA Driver API (libmusa.so.1) shim
 * targeting unmodified Blender 4.5.3 LTS and Blender 5.1.x Cycles GPU backends.
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <musa.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef MUresult(MUSAAPI *pfn_muLaunchCooperativeKernel)(
    MUfunction f, unsigned int gridDimX, unsigned int gridDimY, unsigned int gridDimZ,
    unsigned int blockDimX, unsigned int blockDimY, unsigned int blockDimZ,
    unsigned int sharedMemBytes, MUstream hStream, void **kernelParams);
typedef MUresult(MUSAAPI *pfn_muMemPrefetchAsync)(MUdeviceptr devPtr, size_t count,
                                                  MUdevice dstDevice, MUstream hStream);
typedef MUresult(MUSAAPI *pfn_muMemcpy2DUnaligned)(const MUSA_MEMCPY2D *pCopy);

static int shim_debug(void) {
  static int cached = -1;
  if (cached < 0) {
    const char *e = getenv("CYCLES_MUSA_SHIM_DEBUG");
    cached = (e && e[0] && strcmp(e, "0") != 0) ? 1 : 0;
  }
  return cached;
}

static int shim_sync(void) {
  static int cached = -1;
  if (cached < 0) {
    const char *e = getenv("CYCLES_MUSA_SHIM_SYNC");
    cached = (e && e[0] && strcmp(e, "0") != 0) ? 1 : 0;
  }
  return cached;
}

static MUresult log_ret(const char *fn, MUresult r) {
  if (r != MUSA_SUCCESS && shim_debug()) {
    const char *ename = NULL, *estr = NULL;
    muGetErrorName(r, &ename);
    muGetErrorString(r, &estr);
    fprintf(stderr, "[cycles_musa_shim] %s -> %d (%s: %s)\n", fn, (int)r,
            ename ? ename : "?", estr ? estr : "?");
  }
  return r;
}

static MUresult unsupported(const char *fn) {
  if (shim_debug()) {
    fprintf(stderr, "[cycles_musa_shim] UNSUPPORTED call: %s\n", fn);
  }
  return MUSA_ERROR_NOT_SUPPORTED;
}

/* --------------------------------------------------------------------------
 * Init / Version / Errors
 * -------------------------------------------------------------------------- */

MUresult cuInit(unsigned int Flags) {
  MUresult r = muInit(Flags);
  if (shim_debug()) {
    fprintf(stderr, "[cycles_musa_shim] cuInit(%u) -> %d\n", Flags, (int)r);
  }
  return log_ret("cuInit", r);
}

MUresult cuDriverGetVersion(int *driverVersion) {
  if (!driverVersion) return MUSA_ERROR_INVALID_VALUE;
  int musa_ver = 0;
  MUresult r = muDriverGetVersion(&musa_ver);
  if (r == MUSA_SUCCESS) {
    *driverVersion = 12040; /* Report CUDA 12.4 for Cycles sm_89 */
  }
  if (shim_debug()) {
    fprintf(stderr, "[cycles_musa_shim] cuDriverGetVersion -> 12040 (musa=%d, rc=%d)\n",
            musa_ver, (int)r);
  }
  return log_ret("cuDriverGetVersion", r);
}

MUresult cuGetErrorName(MUresult error, const char **pStr) {
  return muGetErrorName(error, pStr);
}

MUresult cuGetErrorString(MUresult error, const char **pStr) {
  return muGetErrorString(error, pStr);
}

/* --------------------------------------------------------------------------
 * Device Management
 * -------------------------------------------------------------------------- */

MUresult cuDeviceGet(MUdevice *device, int ordinal) {
  return log_ret("cuDeviceGet", muDeviceGet(device, ordinal));
}

MUresult cuDeviceGetCount(int *count) {
  return log_ret("cuDeviceGetCount", muDeviceGetCount(count));
}

MUresult cuDeviceGetName(char *name, int len, MUdevice dev) {
  MUresult r = muDeviceGetName(name, len, dev);
  if (shim_debug() && r == MUSA_SUCCESS) {
    fprintf(stderr, "[cycles_musa_shim] cuDeviceGetName(dev=%d) -> %s\n", dev, name);
  }
  return log_ret("cuDeviceGetName", r);
}

MUresult cuDeviceGetUuid(MUuuid *uuid, MUdevice dev) {
  return log_ret("cuDeviceGetUuid", muDeviceGetUuid(uuid, dev));
}

MUresult cuDeviceTotalMem_v2(size_t *bytes, MUdevice dev) {
  return log_ret("cuDeviceTotalMem_v2", muDeviceTotalMem(bytes, dev));
}

MUresult cuDeviceComputeCapability(int *major, int *minor, MUdevice dev) {
  (void)dev;
  if (!major || !minor) return MUSA_ERROR_INVALID_VALUE;
  *major = 8;
  *minor = 9;
  return MUSA_SUCCESS;
}

MUresult cuDeviceGetAttribute(int *pi, MUdevice_attribute attrib, MUdevice dev) {
  if (!pi) return MUSA_ERROR_INVALID_VALUE;
  switch ((int)attrib) {
    case 75: /* CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR */
      *pi = 8;
      return MUSA_SUCCESS;
    case 76: /* CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR */
      *pi = 9;
      return MUSA_SUCCESS;
    case 83: /* CU_DEVICE_ATTRIBUTE_MANAGED_MEMORY */
      *pi = 0;
      return MUSA_SUCCESS;
    case 89: /* CU_DEVICE_ATTRIBUTE_CONCURRENT_MANAGED_ACCESS */
      *pi = 0;
      return MUSA_SUCCESS;
    default: {
      MUresult r = muDeviceGetAttribute(pi, attrib, dev);
      if (r != MUSA_SUCCESS && shim_debug()) {
        fprintf(stderr, "[cycles_musa_shim] cuDeviceGetAttribute(attr=%d, dev=%d) -> %d\n",
                (int)attrib, dev, (int)r);
      }
      return r;
    }
  }
}

MUresult cuDeviceGetProperties(MUdevprop *prop, MUdevice dev) {
  return log_ret("cuDeviceGetProperties", muDeviceGetProperties(prop, dev));
}

MUresult cuDeviceGetPCIBusId(char *pciBusId, int len, MUdevice dev) {
  return log_ret("cuDeviceGetPCIBusId", muDeviceGetPCIBusId(pciBusId, len, dev));
}

MUresult cuDeviceGetByPCIBusId(MUdevice *dev, const char *pciBusId) {
  return log_ret("cuDeviceGetByPCIBusId", muDeviceGetByPCIBusId(dev, pciBusId));
}

MUresult cuDeviceCanAccessPeer(int *canAccessPeer, MUdevice dev, MUdevice peerDev) {
  return log_ret("cuDeviceCanAccessPeer", muDeviceCanAccessPeer(canAccessPeer, dev, peerDev));
}

MUresult cuDeviceGetP2PAttribute(int *value, MUdevice_P2PAttribute attrib, MUdevice srcDevice,
                                 MUdevice dstDevice) {
  return log_ret("cuDeviceGetP2PAttribute",
                 muDeviceGetP2PAttribute(value, attrib, srcDevice, dstDevice));
}

/* Primary Context */
MUresult cuDevicePrimaryCtxRetain(MUcontext *pctx, MUdevice dev) {
  MUresult r = muDevicePrimaryCtxRetain(pctx, dev);
  if (shim_debug()) fprintf(stderr, "[cycles_musa_shim] cuDevicePrimaryCtxRetain(dev=%d) -> %d (ctx=%p)\n", dev, (int)r, pctx ? (void*)*pctx : NULL);
  return log_ret("cuDevicePrimaryCtxRetain", r);
}

MUresult cuDevicePrimaryCtxRelease(MUdevice dev) {
  MUresult r = muDevicePrimaryCtxRelease(dev);
  if (shim_debug()) fprintf(stderr, "[cycles_musa_shim] cuDevicePrimaryCtxRelease(dev=%d) -> %d\n", dev, (int)r);
  return log_ret("cuDevicePrimaryCtxRelease", r);
}

MUresult cuDevicePrimaryCtxSetFlags(MUdevice dev, unsigned int flags) {
  return log_ret("cuDevicePrimaryCtxSetFlags", muDevicePrimaryCtxSetFlags(dev, flags));
}

MUresult cuDevicePrimaryCtxGetState(MUdevice dev, unsigned int *flags, int *active) {
  return log_ret("cuDevicePrimaryCtxGetState", muDevicePrimaryCtxGetState(dev, flags, active));
}

MUresult cuDevicePrimaryCtxReset(MUdevice dev) {
  return log_ret("cuDevicePrimaryCtxReset", muDevicePrimaryCtxReset(dev));
}

/* --------------------------------------------------------------------------
 * Context Management
 * -------------------------------------------------------------------------- */

MUresult cuCtxCreate_v2(MUcontext *pctx, unsigned int flags, MUdevice dev) {
  MUresult r = muCtxCreate(pctx, flags, dev);
  if (shim_debug()) fprintf(stderr, "[cycles_musa_shim] cuCtxCreate_v2(dev=%d, flags=0x%x) -> %d (ctx=%p)\n", dev, flags, (int)r, pctx ? (void*)*pctx : NULL);
  return log_ret("cuCtxCreate_v2", r);
}

MUresult cuCtxDestroy_v2(MUcontext ctx) {
  if (shim_debug()) fprintf(stderr, "[cycles_musa_shim] cuCtxDestroy_v2(ctx=%p)\n", (void*)ctx);
  return log_ret("cuCtxDestroy_v2", muCtxDestroy(ctx));
}

MUresult cuCtxAttach(MUcontext *pctx, unsigned int flags) {
  return log_ret("cuCtxAttach", muCtxAttach(pctx, flags));
}

MUresult cuCtxDetach(MUcontext ctx) {
  return log_ret("cuCtxDetach", muCtxDetach(ctx));
}

MUresult cuCtxPushCurrent_v2(MUcontext ctx) {
  MUresult r = muCtxPushCurrent(ctx);
  if (shim_debug()) fprintf(stderr, "[cycles_musa_shim] cuCtxPushCurrent_v2(ctx=%p) -> %d\n", (void*)ctx, (int)r);
  return log_ret("cuCtxPushCurrent_v2", r);
}

MUresult cuCtxPopCurrent_v2(MUcontext *pctx) {
  MUresult r = muCtxPopCurrent(pctx);
  if (shim_debug()) fprintf(stderr, "[cycles_musa_shim] cuCtxPopCurrent_v2 -> %d (popped=%p)\n", (int)r, pctx ? (void*)*pctx : NULL);
  return log_ret("cuCtxPopCurrent_v2", r);
}

MUresult cuCtxSetCurrent(MUcontext ctx) {
  MUresult r = muCtxSetCurrent(ctx);
  if (shim_debug()) fprintf(stderr, "[cycles_musa_shim] cuCtxSetCurrent(ctx=%p) -> %d\n", (void*)ctx, (int)r);
  return log_ret("cuCtxSetCurrent", r);
}

MUresult cuCtxGetCurrent(MUcontext *pctx) {
  return log_ret("cuCtxGetCurrent", muCtxGetCurrent(pctx));
}

MUresult cuCtxGetDevice(MUdevice *device) {
  return log_ret("cuCtxGetDevice", muCtxGetDevice(device));
}

MUresult cuCtxGetFlags(unsigned int *flags) {
  return log_ret("cuCtxGetFlags", muCtxGetFlags(flags));
}

MUresult cuCtxGetApiVersion(MUcontext ctx, unsigned int *version) {
  return log_ret("cuCtxGetApiVersion", muCtxGetApiVersion(ctx, version));
}

MUresult cuCtxSynchronize(void) {
  return log_ret("cuCtxSynchronize", muCtxSynchronize());
}

MUresult cuCtxSetLimit(MUlimit limit, size_t value) {
  return log_ret("cuCtxSetLimit", muCtxSetLimit(limit, value));
}

MUresult cuCtxGetLimit(size_t *pvalue, MUlimit limit) {
  return log_ret("cuCtxGetLimit", muCtxGetLimit(pvalue, limit));
}

MUresult cuCtxGetCacheConfig(MUfunc_cache *pconfig) {
  return log_ret("cuCtxGetCacheConfig", muCtxGetCacheConfig(pconfig));
}

MUresult cuCtxSetCacheConfig(MUfunc_cache config) {
  return log_ret("cuCtxSetCacheConfig", muCtxSetCacheConfig(config));
}

MUresult cuCtxGetSharedMemConfig(MUsharedconfig *pConfig) {
  return log_ret("cuCtxGetSharedMemConfig", muCtxGetSharedMemConfig(pConfig));
}

MUresult cuCtxSetSharedMemConfig(MUsharedconfig config) {
  return log_ret("cuCtxSetSharedMemConfig", muCtxSetSharedMemConfig(config));
}

MUresult cuCtxGetStreamPriorityRange(int *leastPriority, int *greatestPriority) {
  return log_ret("cuCtxGetStreamPriorityRange",
                 muCtxGetStreamPriorityRange(leastPriority, greatestPriority));
}

MUresult cuCtxEnablePeerAccess(MUcontext peerContext, unsigned int Flags) {
  return log_ret("cuCtxEnablePeerAccess", muCtxEnablePeerAccess(peerContext, Flags));
}

MUresult cuCtxDisablePeerAccess(MUcontext peerContext) {
  return log_ret("cuCtxDisablePeerAccess", muCtxDisablePeerAccess(peerContext));
}

/* --------------------------------------------------------------------------
 * Memory Management
 * -------------------------------------------------------------------------- */

MUresult cuMemGetInfo_v2(size_t *free_bytes, size_t *total_bytes) {
  return log_ret("cuMemGetInfo_v2", muMemGetInfo(free_bytes, total_bytes));
}

MUresult cuMemAlloc_v2(MUdeviceptr *dptr, size_t bytesize) {
  return log_ret("cuMemAlloc_v2", muMemAlloc(dptr, bytesize));
}

MUresult cuMemAllocPitch_v2(MUdeviceptr *dptr, size_t *pPitch, size_t WidthInBytes,
                            size_t Height, unsigned int ElementSizeBytes) {
  return log_ret("cuMemAllocPitch_v2",
                 muMemAllocPitch(dptr, pPitch, WidthInBytes, Height, ElementSizeBytes));
}

MUresult cuMemFree_v2(MUdeviceptr dptr) {
  return log_ret("cuMemFree_v2", muMemFree(dptr));
}

MUresult cuMemGetAddressRange_v2(MUdeviceptr *pbase, size_t *psize, MUdeviceptr dptr) {
  return log_ret("cuMemGetAddressRange_v2", muMemGetAddressRange(pbase, psize, dptr));
}

MUresult cuMemAllocHost_v2(void **pp, size_t bytesize) {
  return log_ret("cuMemAllocHost_v2", muMemAllocHost(pp, bytesize));
}

MUresult cuMemFreeHost(void *p) {
  return log_ret("cuMemFreeHost", muMemFreeHost(p));
}

MUresult cuMemHostAlloc(void **pp, size_t bytesize, unsigned int Flags) {
  return log_ret("cuMemHostAlloc", muMemHostAlloc(pp, bytesize, Flags));
}

MUresult cuMemHostGetDevicePointer_v2(MUdeviceptr *pdptr, void *p, unsigned int Flags) {
  return log_ret("cuMemHostGetDevicePointer_v2", muMemHostGetDevicePointer(pdptr, p, Flags));
}

MUresult cuMemHostGetFlags(unsigned int *pFlags, void *p) {
  return log_ret("cuMemHostGetFlags", muMemHostGetFlags(pFlags, p));
}

MUresult cuMemHostRegister_v2(void *p, size_t bytesize, unsigned int Flags) {
  return log_ret("cuMemHostRegister_v2", muMemHostRegister(p, bytesize, Flags));
}

MUresult cuMemHostUnregister(void *p) {
  return log_ret("cuMemHostUnregister", muMemHostUnregister(p));
}

MUresult cuMemAllocManaged(MUdeviceptr *dptr, size_t bytesize, unsigned int flags) {
  return log_ret("cuMemAllocManaged", muMemAllocManaged(dptr, bytesize, flags));
}

MUresult cuMemAdvise(MUdeviceptr devPtr, size_t count, MUmem_advise advice, MUdevice device) {
  return log_ret("cuMemAdvise", muMemAdvise(devPtr, count, advice, device));
}

MUresult cuMemPrefetchAsync(MUdeviceptr devPtr, size_t count, MUdevice dstDevice,
                            MUstream hStream) {
  static pfn_muMemPrefetchAsync fn = NULL;
  static int resolved = 0;
  if (!resolved) {
    fn = (pfn_muMemPrefetchAsync)dlsym(RTLD_DEFAULT, "muMemPrefetchAsync");
    resolved = 1;
  }
  if (!fn) {
    return unsupported("cuMemPrefetchAsync");
  }
  return log_ret("cuMemPrefetchAsync", fn(devPtr, count, dstDevice, hStream));
}

MUresult cuMemRangeGetAttribute(void *data, size_t dataSize, MUmem_range_attribute attribute,
                                MUdeviceptr devPtr, size_t count) {
  return log_ret("cuMemRangeGetAttribute",
                 muMemRangeGetAttribute(data, dataSize, attribute, devPtr, count));
}

MUresult cuMemRangeGetAttributes(void **data, size_t *dataSizes,
                                 MUmem_range_attribute *attributes, size_t numAttributes,
                                 MUdeviceptr devPtr, size_t count) {
  return log_ret("cuMemRangeGetAttributes",
                 muMemRangeGetAttributes(data, dataSizes, attributes, numAttributes, devPtr, count));
}

/* Kernel params tracking (used for debug logging and split intersect-module mirroring) */
static MUdeviceptr g_kernel_params_dptr = 0;
static size_t g_kernel_params_size = 0;
static MUmodule g_isect_main_mod = NULL;
static MUmodule g_isect_mod = NULL;
static MUdeviceptr g_isect_kp_dptr = 0;
static size_t g_isect_kp_size = 0;

static MUresult mirror_kernel_params_htod(MUdeviceptr dstDevice, const void *srcHost,
                                          size_t ByteCount, MUstream hStream, int is_async) {
  if (g_isect_kp_dptr == 0 || g_kernel_params_dptr == 0 || !srcHost || ByteCount == 0) {
    return MUSA_SUCCESS;
  }
  if (dstDevice < g_kernel_params_dptr ||
      dstDevice + ByteCount > g_kernel_params_dptr + g_kernel_params_size) {
    return MUSA_SUCCESS;
  }
  size_t offset = (size_t)(dstDevice - g_kernel_params_dptr);
  if (offset + ByteCount > g_isect_kp_size) {
    return MUSA_ERROR_INVALID_VALUE;
  }
  MUdeviceptr mirror_dst = g_isect_kp_dptr + offset;
  if (shim_debug()) {
    fprintf(stderr, "[cycles_musa_shim] mirror kernel_params+0x%zx (%zu B) -> 0x%llx (async=%d)\n",
            offset, ByteCount, (unsigned long long)mirror_dst, is_async);
  }
  return is_async ? muMemcpyHtoDAsync(mirror_dst, srcHost, ByteCount, hStream)
                  : muMemcpyHtoD(mirror_dst, srcHost, ByteCount);
}

/* Memcpy */
MUresult cuMemcpy(MUdeviceptr dst, MUdeviceptr src, size_t ByteCount) {
  return log_ret("cuMemcpy", muMemcpy(dst, src, ByteCount));
}

MUresult cuMemcpyAsync(MUdeviceptr dst, MUdeviceptr src, size_t ByteCount, MUstream hStream) {
  return log_ret("cuMemcpyAsync", muMemcpyAsync(dst, src, ByteCount, hStream));
}

static void debug_log_htod_kernel_params(const char *fn, MUdeviceptr dstDevice, const void *srcHost,
                                         size_t ByteCount) {
  if (!shim_debug() || g_kernel_params_dptr == 0 || !srcHost) return;
  if (dstDevice < g_kernel_params_dptr || dstDevice >= g_kernel_params_dptr + g_kernel_params_size) {
    return;
  }
  size_t offset = (size_t)(dstDevice - g_kernel_params_dptr);
  fprintf(stderr, "[cycles_musa_shim] %s(kernel_params+0x%zx, bytes=%zu)\n", fn, offset, ByteCount);
  if (offset + ByteCount >= 4880 && offset <= 4880 - 168) {
    /* KernelParamsCUDA tail (offset 4712..4880): queue_counter, sort_key_counter[16],
     * next_shadow_path_index, next_main_path_index, sort_partition_key_offsets,
     * sort_partition_divisor */
    size_t tail_kp_off = 4880 - 168;
    const uint8_t *base = (const uint8_t *)srcHost + (tail_kp_off - offset);
    const uint64_t *u64 = (const uint64_t *)base;
    const uint32_t *u32 = (const uint32_t *)base;
    fprintf(stderr,
            "[cycles_musa_shim] kernel_params tail: queue_counter=0x%llx sort_key[0..3]=0x%llx,0x%llx,0x%llx,0x%llx sort_key[7]=0x%llx sort_key[9]=0x%llx next_shadow=0x%llx next_main=0x%llx sort_part_off=0x%llx sort_div=%u\n",
            (unsigned long long)u64[0], (unsigned long long)u64[1], (unsigned long long)u64[2],
            (unsigned long long)u64[3], (unsigned long long)u64[4], (unsigned long long)u64[8],
            (unsigned long long)u64[10], (unsigned long long)u64[17], (unsigned long long)u64[18],
            (unsigned long long)u64[19], u32[40]);
  }
}

static void debug_log_dtoh_small(const char *fn, void *dstHost, MUdeviceptr srcDevice,
                                 size_t ByteCount) {
  if (!shim_debug() || ByteCount > 256 || !dstHost) return;
  size_t n_ints = ByteCount / sizeof(int32_t);
  const int32_t *vals = (const int32_t *)dstHost;
  fprintf(stderr, "[cycles_musa_shim] %s(src=0x%llx, bytes=%zu) int32[%zu]:", fn,
          (unsigned long long)srcDevice, ByteCount, n_ints);
  for (size_t i = 0; i < n_ints; i++) {
    fprintf(stderr, " [%zu]=%d", i, vals[i]);
  }
  fprintf(stderr, "\n");
}

MUresult cuMemcpyHtoD_v2(MUdeviceptr dstDevice, const void *srcHost, size_t ByteCount) {
  debug_log_htod_kernel_params("cuMemcpyHtoD_v2", dstDevice, srcHost, ByteCount);
  MUresult r = muMemcpyHtoD(dstDevice, srcHost, ByteCount);
  if (r == MUSA_SUCCESS) {
    r = mirror_kernel_params_htod(dstDevice, srcHost, ByteCount, NULL, 0);
  }
  return log_ret("cuMemcpyHtoD_v2", r);
}

MUresult cuMemcpyHtoDAsync_v2(MUdeviceptr dstDevice, const void *srcHost, size_t ByteCount,
                              MUstream hStream) {
  debug_log_htod_kernel_params("cuMemcpyHtoDAsync_v2", dstDevice, srcHost, ByteCount);
  MUresult r = muMemcpyHtoDAsync(dstDevice, srcHost, ByteCount, hStream);
  if (r == MUSA_SUCCESS) {
    r = mirror_kernel_params_htod(dstDevice, srcHost, ByteCount, hStream, 1);
  }
  return log_ret("cuMemcpyHtoDAsync_v2", r);
}

MUresult cuMemcpyDtoH_v2(void *dstHost, MUdeviceptr srcDevice, size_t ByteCount) {
  MUresult r = muMemcpyDtoH(dstHost, srcDevice, ByteCount);
  if (r == MUSA_SUCCESS) {
    debug_log_dtoh_small("cuMemcpyDtoH_v2", dstHost, srcDevice, ByteCount);
  }
  return log_ret("cuMemcpyDtoH_v2", r);
}

MUresult cuMemcpyDtoHAsync_v2(void *dstHost, MUdeviceptr srcDevice, size_t ByteCount,
                              MUstream hStream) {
  MUresult r = muMemcpyDtoHAsync(dstHost, srcDevice, ByteCount, hStream);
  if (r == MUSA_SUCCESS && shim_debug() && ByteCount <= 256) {
    muStreamSynchronize(hStream);
    debug_log_dtoh_small("cuMemcpyDtoHAsync_v2", dstHost, srcDevice, ByteCount);
  }
  return log_ret("cuMemcpyDtoHAsync_v2", r);
}

MUresult cuMemcpyDtoD_v2(MUdeviceptr dstDevice, MUdeviceptr srcDevice, size_t ByteCount) {
  return log_ret("cuMemcpyDtoD_v2", muMemcpyDtoD(dstDevice, srcDevice, ByteCount));
}

MUresult cuMemcpyDtoDAsync_v2(MUdeviceptr dstDevice, MUdeviceptr srcDevice, size_t ByteCount,
                              MUstream hStream) {
  return log_ret("cuMemcpyDtoDAsync_v2", muMemcpyDtoDAsync(dstDevice, srcDevice, ByteCount, hStream));
}

MUresult cuMemcpyAtoH_v2(void *dstHost, MUarray srcArray, size_t srcOffset, size_t ByteCount) {
  return log_ret("cuMemcpyAtoH_v2", muMemcpyAtoH(dstHost, srcArray, srcOffset, ByteCount));
}

MUresult cuMemcpyAtoHAsync_v2(void *dstHost, MUarray srcArray, size_t srcOffset, size_t ByteCount,
                              MUstream hStream) {
  return log_ret("cuMemcpyAtoHAsync_v2",
                 muMemcpyAtoHAsync(dstHost, srcArray, srcOffset, ByteCount, hStream));
}

MUresult cuMemcpyHtoA_v2(MUarray dstArray, size_t dstOffset, const void *srcHost,
                         size_t ByteCount) {
  return log_ret("cuMemcpyHtoA_v2", muMemcpyHtoA(dstArray, dstOffset, srcHost, ByteCount));
}

MUresult cuMemcpyHtoAAsync_v2(MUarray dstArray, size_t dstOffset, const void *srcHost,
                              size_t ByteCount, MUstream hStream) {
  return log_ret("cuMemcpyHtoAAsync_v2",
                 muMemcpyHtoAAsync(dstArray, dstOffset, srcHost, ByteCount, hStream));
}

MUresult cuMemcpyAtoD_v2(MUdeviceptr dstDevice, MUarray srcArray, size_t srcOffset,
                         size_t ByteCount) {
  return log_ret("cuMemcpyAtoD_v2", muMemcpyAtoD(dstDevice, srcArray, srcOffset, ByteCount));
}

MUresult cuMemcpyDtoA_v2(MUarray dstArray, size_t dstOffset, MUdeviceptr srcDevice,
                         size_t ByteCount) {
  return log_ret("cuMemcpyDtoA_v2", muMemcpyDtoA(dstArray, dstOffset, srcDevice, ByteCount));
}

MUresult cuMemcpyAtoA_v2(MUarray dstArray, size_t dstOffset, MUarray srcArray, size_t srcOffset,
                         size_t ByteCount) {
  return log_ret("cuMemcpyAtoA_v2",
                 muMemcpyAtoA(dstArray, dstOffset, srcArray, srcOffset, ByteCount));
}

MUresult cuMemcpy2D_v2(const MUSA_MEMCPY2D *pCopy) {
  return log_ret("cuMemcpy2D_v2", muMemcpy2D(pCopy));
}

MUresult cuMemcpy2DUnaligned_v2(const MUSA_MEMCPY2D *pCopy) {
  static pfn_muMemcpy2DUnaligned fn = NULL;
  static int resolved = 0;
  if (!resolved) {
    fn = (pfn_muMemcpy2DUnaligned)dlsym(RTLD_DEFAULT, "muMemcpy2DUnaligned_v2");
    if (!fn) {
      fn = (pfn_muMemcpy2DUnaligned)dlsym(RTLD_DEFAULT, "muMemcpy2DUnaligned");
    }
    resolved = 1;
  }
  if (fn) {
    return log_ret("cuMemcpy2DUnaligned_v2", fn(pCopy));
  }
  return log_ret("cuMemcpy2DUnaligned_v2(fallback->muMemcpy2D)", muMemcpy2D(pCopy));
}

MUresult cuMemcpy2DAsync_v2(const MUSA_MEMCPY2D *pCopy, MUstream hStream) {
  return log_ret("cuMemcpy2DAsync_v2", muMemcpy2DAsync(pCopy, hStream));
}

MUresult cuMemcpy3D_v2(const MUSA_MEMCPY3D *pCopy) {
  return log_ret("cuMemcpy3D_v2", muMemcpy3D(pCopy));
}

MUresult cuMemcpy3DAsync_v2(const MUSA_MEMCPY3D *pCopy, MUstream hStream) {
  return log_ret("cuMemcpy3DAsync_v2", muMemcpy3DAsync(pCopy, hStream));
}

MUresult cuMemcpyPeer(MUdeviceptr dstDevice, MUcontext dstContext, MUdeviceptr srcDevice,
                      MUcontext srcContext, size_t ByteCount) {
  return log_ret("cuMemcpyPeer",
                 muMemcpyPeer(dstDevice, dstContext, srcDevice, srcContext, ByteCount));
}

MUresult cuMemcpyPeerAsync(MUdeviceptr dstDevice, MUcontext dstContext, MUdeviceptr srcDevice,
                           MUcontext srcContext, size_t ByteCount, MUstream hStream) {
  return log_ret("cuMemcpyPeerAsync",
                 muMemcpyPeerAsync(dstDevice, dstContext, srcDevice, srcContext, ByteCount, hStream));
}

MUresult cuMemcpy3DPeer(const MUSA_MEMCPY3D_PEER *pCopy) {
  return log_ret("cuMemcpy3DPeer", muMemcpy3DPeer(pCopy));
}

MUresult cuMemcpy3DPeerAsync(const MUSA_MEMCPY3D_PEER *pCopy, MUstream hStream) {
  return log_ret("cuMemcpy3DPeerAsync", muMemcpy3DPeerAsync(pCopy, hStream));
}

/* Memset */
MUresult cuMemsetD8_v2(MUdeviceptr dstDevice, unsigned char uc, size_t N) {
  return log_ret("cuMemsetD8_v2", muMemsetD8(dstDevice, uc, N));
}
MUresult cuMemsetD8Async(MUdeviceptr dstDevice, unsigned char uc, size_t N, MUstream hStream) {
  return log_ret("cuMemsetD8Async", muMemsetD8Async(dstDevice, uc, N, hStream));
}
MUresult cuMemsetD16_v2(MUdeviceptr dstDevice, unsigned short us, size_t N) {
  return log_ret("cuMemsetD16_v2", muMemsetD16(dstDevice, us, N));
}
MUresult cuMemsetD16Async(MUdeviceptr dstDevice, unsigned short us, size_t N, MUstream hStream) {
  return log_ret("cuMemsetD16Async", muMemsetD16Async(dstDevice, us, N, hStream));
}
MUresult cuMemsetD32_v2(MUdeviceptr dstDevice, unsigned int ui, size_t N) {
  return log_ret("cuMemsetD32_v2", muMemsetD32(dstDevice, ui, N));
}
MUresult cuMemsetD32Async(MUdeviceptr dstDevice, unsigned int ui, size_t N, MUstream hStream) {
  return log_ret("cuMemsetD32Async", muMemsetD32Async(dstDevice, ui, N, hStream));
}
MUresult cuMemsetD2D8_v2(MUdeviceptr dstDevice, size_t dstPitch, unsigned char uc, size_t Width,
                         size_t Height) {
  return log_ret("cuMemsetD2D8_v2", muMemsetD2D8(dstDevice, dstPitch, uc, Width, Height));
}
MUresult cuMemsetD2D8Async(MUdeviceptr dstDevice, size_t dstPitch, unsigned char uc, size_t Width,
                           size_t Height, MUstream hStream) {
  return log_ret("cuMemsetD2D8Async",
                 muMemsetD2D8Async(dstDevice, dstPitch, uc, Width, Height, hStream));
}
MUresult cuMemsetD2D16_v2(MUdeviceptr dstDevice, size_t dstPitch, unsigned short us, size_t Width,
                          size_t Height) {
  return log_ret("cuMemsetD2D16_v2", muMemsetD2D16(dstDevice, dstPitch, us, Width, Height));
}
MUresult cuMemsetD2D16Async(MUdeviceptr dstDevice, size_t dstPitch, unsigned short us, size_t Width,
                            size_t Height, MUstream hStream) {
  return log_ret("cuMemsetD2D16Async",
                 muMemsetD2D16Async(dstDevice, dstPitch, us, Width, Height, hStream));
}
MUresult cuMemsetD2D32_v2(MUdeviceptr dstDevice, size_t dstPitch, unsigned int ui, size_t Width,
                          size_t Height) {
  return log_ret("cuMemsetD2D32_v2", muMemsetD2D32(dstDevice, dstPitch, ui, Width, Height));
}
MUresult cuMemsetD2D32Async(MUdeviceptr dstDevice, size_t dstPitch, unsigned int ui, size_t Width,
                            size_t Height, MUstream hStream) {
  return log_ret("cuMemsetD2D32Async",
                 muMemsetD2D32Async(dstDevice, dstPitch, ui, Width, Height, hStream));
}

/* --------------------------------------------------------------------------
 * Arrays / Mipmaps / Texture Objects
 * -------------------------------------------------------------------------- */

MUresult cuArrayCreate_v2(MUarray *pHandle, const MUSA_ARRAY_DESCRIPTOR *pAllocateArray) {
  return log_ret("cuArrayCreate_v2", muArrayCreate(pHandle, pAllocateArray));
}

MUresult cuArrayGetDescriptor_v2(MUSA_ARRAY_DESCRIPTOR *pArrayDescriptor, MUarray hArray) {
  return log_ret("cuArrayGetDescriptor_v2", muArrayGetDescriptor(pArrayDescriptor, hArray));
}

MUresult cuArrayDestroy(MUarray hArray) {
  return log_ret("cuArrayDestroy", muArrayDestroy(hArray));
}

MUresult cuArray3DCreate_v2(MUarray *pHandle, const MUSA_ARRAY3D_DESCRIPTOR *pAllocateArray) {
  return log_ret("cuArray3DCreate_v2", muArray3DCreate(pHandle, pAllocateArray));
}

MUresult cuArray3DGetDescriptor_v2(MUSA_ARRAY3D_DESCRIPTOR *pArrayDescriptor, MUarray hArray) {
  return log_ret("cuArray3DGetDescriptor_v2", muArray3DGetDescriptor(pArrayDescriptor, hArray));
}

MUresult cuMipmappedArrayCreate(MUmipmappedArray *pHandle,
                                const MUSA_ARRAY3D_DESCRIPTOR *pMipmappedArrayDesc,
                                unsigned int numMipmapLevels) {
  return log_ret("cuMipmappedArrayCreate",
                 muMipmappedArrayCreate(pHandle, pMipmappedArrayDesc, numMipmapLevels));
}

MUresult cuMipmappedArrayGetLevel(MUarray *pLevelArray, MUmipmappedArray hMipmappedArray,
                                  unsigned int level) {
  return log_ret("cuMipmappedArrayGetLevel",
                 muMipmappedArrayGetLevel(pLevelArray, hMipmappedArray, level));
}

MUresult cuMipmappedArrayDestroy(MUmipmappedArray hMipmappedArray) {
  return log_ret("cuMipmappedArrayDestroy", muMipmappedArrayDestroy(hMipmappedArray));
}

#define MAX_FALLBACK_TEX_ARRAYS 512
static pthread_mutex_t g_tex_mu = PTHREAD_MUTEX_INITIALIZER;
static struct {
  MUtexObject tex;
  MUarray arr;
} g_tex_arrays[MAX_FALLBACK_TEX_ARRAYS];

static size_t array_format_elem_bytes(MUarray_format fmt) {
  switch (fmt) {
    case MU_AD_FORMAT_UNSIGNED_INT8:
    case MU_AD_FORMAT_SIGNED_INT8:
      return 1;
    case MU_AD_FORMAT_UNSIGNED_INT16:
    case MU_AD_FORMAT_SIGNED_INT16:
    case MU_AD_FORMAT_HALF:
      return 2;
    case MU_AD_FORMAT_UNSIGNED_INT32:
    case MU_AD_FORMAT_SIGNED_INT32:
    case MU_AD_FORMAT_FLOAT:
      return 4;
    default:
      return 0;
  }
}

static int track_tex_array(MUtexObject tex, MUarray arr) {
  if (!tex || !arr) return 0;
  int stored = 0;
  pthread_mutex_lock(&g_tex_mu);
  for (int i = 0; i < MAX_FALLBACK_TEX_ARRAYS; i++) {
    if (g_tex_arrays[i].tex == 0 || g_tex_arrays[i].tex == tex) {
      g_tex_arrays[i].tex = tex;
      g_tex_arrays[i].arr = arr;
      stored = 1;
      break;
    }
  }
  pthread_mutex_unlock(&g_tex_mu);
  return stored;
}

static MUarray take_tex_array(MUtexObject tex) {
  if (!tex) return NULL;
  MUarray arr = NULL;
  pthread_mutex_lock(&g_tex_mu);
  for (int i = 0; i < MAX_FALLBACK_TEX_ARRAYS; i++) {
    if (g_tex_arrays[i].tex == tex) {
      arr = g_tex_arrays[i].arr;
      g_tex_arrays[i].tex = 0;
      g_tex_arrays[i].arr = NULL;
      break;
    }
  }
  pthread_mutex_unlock(&g_tex_mu);
  return arr;
}

MUresult cuTexObjectCreate(MUtexObject *pTexObject, const MUSA_RESOURCE_DESC *pResDesc,
                           const MUSA_TEXTURE_DESC *pTexDesc,
                           const MUSA_RESOURCE_VIEW_DESC *pResViewDesc) {
  MUresult r = muTexObjectCreate(pTexObject, pResDesc, pTexDesc, pResViewDesc);
  if (r == MUSA_ERROR_INVALID_VALUE && pTexObject && pResDesc &&
      pResDesc->resType == MU_RESOURCE_TYPE_PITCH2D) {
    /*
     * MTT S5000 limits MU_RESOURCE_TYPE_PITCH2D to MAXIMUM_TEXTURE2D_LINEAR_PITCH=65408 bytes
     * and 128-byte pitch alignment (blocking >=4K RGBA32F EXR/HDR images and unaligned pitches).
     * Transparently promote failing PITCH2D textures to MU_RESOURCE_TYPE_ARRAY, which supports
     * up to 16K textures and full float32 RGBA in hardware.
     */
    const size_t w = pResDesc->res.pitch2D.width;
    const size_t h = pResDesc->res.pitch2D.height;
    const size_t pitch = pResDesc->res.pitch2D.pitchInBytes;
    const MUarray_format fmt = pResDesc->res.pitch2D.format;
    const unsigned int ch = pResDesc->res.pitch2D.numChannels;
    const MUdeviceptr dev_ptr = pResDesc->res.pitch2D.devPtr;
    const size_t elem_bytes = array_format_elem_bytes(fmt);
    if (elem_bytes > 0 && ch > 0 && w > 0 && h > 0 && dev_ptr != 0) {
      MUSA_ARRAY_DESCRIPTOR ad;
      memset(&ad, 0, sizeof(ad));
      ad.Width = w;
      ad.Height = h;
      ad.Format = fmt;
      ad.NumChannels = ch;
      MUarray arr = NULL;
      MUresult r_arr = muArrayCreate(&arr, &ad);
      MUresult r_cp = MUSA_SUCCESS;
      MUresult r_tex = MUSA_ERROR_UNKNOWN;
      if (r_arr == MUSA_SUCCESS && arr != NULL) {
        MUSA_MEMCPY2D cp;
        memset(&cp, 0, sizeof(cp));
        cp.srcMemoryType = MU_MEMORYTYPE_DEVICE;
        cp.srcDevice = dev_ptr;
        cp.srcPitch = pitch;
        cp.dstMemoryType = MU_MEMORYTYPE_ARRAY;
        cp.dstArray = arr;
        cp.WidthInBytes = w * (size_t)ch * elem_bytes;
        cp.Height = h;
        r_cp = muMemcpy2D(&cp);
        if (r_cp == MUSA_SUCCESS) {
          MUSA_RESOURCE_DESC arr_rd;
          memset(&arr_rd, 0, sizeof(arr_rd));
          arr_rd.resType = MU_RESOURCE_TYPE_ARRAY;
          arr_rd.res.array.hArray = arr;
          r_tex = muTexObjectCreate(pTexObject, &arr_rd, pTexDesc, pResViewDesc);
          if (r_tex == MUSA_SUCCESS && *pTexObject != 0) {
            if (!track_tex_array(*pTexObject, arr)) {
              muTexObjectDestroy(*pTexObject);
              *pTexObject = 0;
              muArrayDestroy(arr);
              fprintf(stderr,
                      "[cycles_musa_shim] cuTexObjectCreate fallback table full (%d entries)\n",
                      MAX_FALLBACK_TEX_ARRAYS);
            } else {
              if (shim_debug()) {
                fprintf(stderr,
                        "[cycles_musa_shim] cuTexObjectCreate PITCH2D(%zux%zu pitch=%zu fmt=0x%x ch=%u)"
                        " -> MUarray fallback OK (tex=%llu)\n",
                        w, h, pitch, (unsigned)fmt, ch, (unsigned long long)*pTexObject);
              }
              return MUSA_SUCCESS;
            }
          }
        }
        muArrayDestroy(arr);
      }
      fprintf(stderr,
              "[cycles_musa_shim] cuTexObjectCreate PITCH2D(%zux%zu pitch=%zu fmt=0x%x ch=%u) fallback failed:"
              " r_arr=%d r_cp=%d r_tex=%d\n",
              w, h, pitch, (unsigned)fmt, ch, (int)r_arr, (int)r_cp, (int)r_tex);
    }
  }
  if (r != MUSA_SUCCESS || shim_debug()) {
    if (pResDesc && pResDesc->resType == MU_RESOURCE_TYPE_PITCH2D) {
      fprintf(stderr,
              "[cycles_musa_shim] cuTexObjectCreate(resType=3 w=%zu h=%zu pitch=%zu fmt=0x%x ch=%u filter=%d flags=0x%x) -> %d (tex=%llu)\n",
              pResDesc->res.pitch2D.width, pResDesc->res.pitch2D.height,
              pResDesc->res.pitch2D.pitchInBytes, (unsigned)pResDesc->res.pitch2D.format,
              pResDesc->res.pitch2D.numChannels, pTexDesc ? (int)pTexDesc->filterMode : -1,
              pTexDesc ? pTexDesc->flags : 0, (int)r,
              pTexObject ? (unsigned long long)*pTexObject : 0ULL);
    } else {
      fprintf(stderr,
              "[cycles_musa_shim] cuTexObjectCreate(resType=%d filter=%d flags=0x%x) -> %d (tex=%llu)\n",
              pResDesc ? (int)pResDesc->resType : -1, pTexDesc ? (int)pTexDesc->filterMode : -1,
              pTexDesc ? pTexDesc->flags : 0, (int)r,
              pTexObject ? (unsigned long long)*pTexObject : 0ULL);
    }
  }
  return r;
}

MUresult cuTexObjectDestroy(MUtexObject texObject) {
  MUresult r = muTexObjectDestroy(texObject);
  MUarray arr = take_tex_array(texObject);
  if (arr != NULL) {
    muArrayDestroy(arr);
  }
  return log_ret("cuTexObjectDestroy", r);
}

MUresult cuTexObjectGetResourceDesc(MUSA_RESOURCE_DESC *pResDesc, MUtexObject texObject) {
  return log_ret("cuTexObjectGetResourceDesc", muTexObjectGetResourceDesc(pResDesc, texObject));
}

MUresult cuTexObjectGetTextureDesc(MUSA_TEXTURE_DESC *pTexDesc, MUtexObject texObject) {
  return log_ret("cuTexObjectGetTextureDesc", muTexObjectGetTextureDesc(pTexDesc, texObject));
}

MUresult cuTexObjectGetResourceViewDesc(MUSA_RESOURCE_VIEW_DESC *pResViewDesc,
                                        MUtexObject texObject) {
  return log_ret("cuTexObjectGetResourceViewDesc",
                 muTexObjectGetResourceViewDesc(pResViewDesc, texObject));
}

MUresult cuSurfObjectCreate(MUsurfObject *pSurfObject, const MUSA_RESOURCE_DESC *pResDesc) {
  return log_ret("cuSurfObjectCreate", muSurfObjectCreate(pSurfObject, pResDesc));
}

MUresult cuSurfObjectDestroy(MUsurfObject surfObject) {
  return log_ret("cuSurfObjectDestroy", muSurfObjectDestroy(surfObject));
}

MUresult cuSurfObjectGetResourceDesc(MUSA_RESOURCE_DESC *pResDesc, MUsurfObject surfObject) {
  return log_ret("cuSurfObjectGetResourceDesc", muSurfObjectGetResourceDesc(pResDesc, surfObject));
}

/* --------------------------------------------------------------------------
 * Module / Function / Launch (with explicit CYCLES_MUSA_KERNEL override)
 * -------------------------------------------------------------------------- */

#define MAX_TRACKED_MODULES 64
static pthread_mutex_t g_mod_mu = PTHREAD_MUTEX_INITIALIZER;
static struct {
  MUmodule mod;
  MUcontext ctx;
} g_mod_ctx[MAX_TRACKED_MODULES];

#define MAX_TRACKED_FUNCS 256
static struct {
  MUfunction fn;
  char name[96];
} g_func_names[MAX_TRACKED_FUNCS];

static void track_func_name(MUfunction fn, const char *name) {
  if (!fn || !name) return;
  pthread_mutex_lock(&g_mod_mu);
  for (int i = 0; i < MAX_TRACKED_FUNCS; i++) {
    if (g_func_names[i].fn == NULL || g_func_names[i].fn == fn) {
      g_func_names[i].fn = fn;
      snprintf(g_func_names[i].name, sizeof(g_func_names[i].name), "%s", name);
      break;
    }
  }
  pthread_mutex_unlock(&g_mod_mu);
}

static const char *lookup_func_name(MUfunction fn) {
  const char *res = "?";
  pthread_mutex_lock(&g_mod_mu);
  for (int i = 0; i < MAX_TRACKED_FUNCS; i++) {
    if (g_func_names[i].fn == fn) {
      res = g_func_names[i].name;
      break;
    }
  }
  pthread_mutex_unlock(&g_mod_mu);
  return res;
}

static void track_mod_ctx(MUmodule mod, MUcontext ctx) {
  pthread_mutex_lock(&g_mod_mu);
  for (int i = 0; i < MAX_TRACKED_MODULES; i++) {
    if (g_mod_ctx[i].mod == NULL || g_mod_ctx[i].mod == mod) {
      g_mod_ctx[i].mod = mod;
      g_mod_ctx[i].ctx = ctx;
      break;
    }
  }
  pthread_mutex_unlock(&g_mod_mu);
}

static MUcontext take_mod_ctx(MUmodule mod) {
  MUcontext ctx = NULL;
  pthread_mutex_lock(&g_mod_mu);
  for (int i = 0; i < MAX_TRACKED_MODULES; i++) {
    if (g_mod_ctx[i].mod == mod) {
      ctx = g_mod_ctx[i].ctx;
      g_mod_ctx[i].mod = NULL;
      g_mod_ctx[i].ctx = NULL;
      break;
    }
  }
  pthread_mutex_unlock(&g_mod_mu);
  return ctx;
}

static int is_split_intersect_kernel(const char *name) {
  if (!name) return 0;
  return (strcmp(name, "kernel_gpu_integrator_intersect_closest") == 0 ||
          strcmp(name, "kernel_gpu_integrator_intersect_shadow") == 0);
}

static MUresult load_musa_kernel_override(MUmodule *module, const char *caller) {
  if (!module) return MUSA_ERROR_INVALID_VALUE;
  const char *kpath = getenv("CYCLES_MUSA_KERNEL");
  if (!kpath || !kpath[0]) {
    fprintf(stderr,
            "[cycles_musa_shim] %s failed: CYCLES_MUSA_KERNEL environment variable is unset or empty\n",
            caller);
    return MUSA_ERROR_FILE_NOT_FOUND;
  }
  if (access(kpath, R_OK) != 0) {
    fprintf(stderr, "[cycles_musa_shim] %s failed: CYCLES_MUSA_KERNEL=%s is not readable\n",
            caller, kpath);
    return MUSA_ERROR_FILE_NOT_FOUND;
  }
  MUresult r = muModuleLoad(module, kpath);
  if (r == MUSA_SUCCESS) {
    MUcontext cur = NULL;
    muCtxGetCurrent(&cur);
    track_mod_ctx(*module, cur);

    /* Optional split intersect module (routes intersect_closest / intersect_shadow). */
    const char *ipath = getenv("CYCLES_MUSA_INTERSECT_KERNEL");
    if (ipath && ipath[0]) {
      if (access(ipath, R_OK) != 0) {
        fprintf(stderr,
                "[cycles_musa_shim] %s failed: CYCLES_MUSA_INTERSECT_KERNEL=%s is not readable\n",
                caller, ipath);
        muModuleUnload(*module);
        *module = NULL;
        return MUSA_ERROR_FILE_NOT_FOUND;
      }
      MUmodule imod = NULL;
      MUresult ir = muModuleLoad(&imod, ipath);
      if (ir != MUSA_SUCCESS) {
        fprintf(stderr, "[cycles_musa_shim] %s -> muModuleLoad(intersect=%s) failed: %d\n",
                caller, ipath, (int)ir);
        muModuleUnload(*module);
        *module = NULL;
        return ir;
      }
      MUdeviceptr main_kp = 0, isect_kp = 0;
      size_t main_sz = 0, isect_sz = 0;
      MUresult gm1 = muModuleGetGlobal(&main_kp, &main_sz, *module, "kernel_params");
      MUresult gm2 = muModuleGetGlobal(&isect_kp, &isect_sz, imod, "kernel_params");
      if (gm1 != MUSA_SUCCESS || gm2 != MUSA_SUCCESS || main_sz == 0 || main_sz != isect_sz) {
        fprintf(stderr,
                "[cycles_musa_shim] %s failed: kernel_params mismatch main(rc=%d,sz=%zu) vs intersect(rc=%d,sz=%zu)\n",
                caller, (int)gm1, main_sz, (int)gm2, isect_sz);
        muModuleUnload(imod);
        muModuleUnload(*module);
        *module = NULL;
        return MUSA_ERROR_INVALID_VALUE;
      }
      g_isect_main_mod = *module;
      g_isect_mod = imod;
      g_kernel_params_dptr = main_kp;
      g_kernel_params_size = main_sz;
      g_isect_kp_dptr = isect_kp;
      g_isect_kp_size = isect_sz;
      if (shim_debug()) {
        fprintf(stderr,
                "[cycles_musa_shim] split intersect module loaded: %s (main_kp=0x%llx, isect_kp=0x%llx, bytes=%zu)\n",
                ipath, (unsigned long long)main_kp, (unsigned long long)isect_kp, isect_sz);
      }
    }

    const char *stack_env = getenv("CYCLES_MUSA_STACK_SIZE");
    if (stack_env && stack_env[0]) {
      size_t cur_stack = 0;
      MUresult gl_rc = muCtxGetLimit(&cur_stack, MU_LIMIT_STACK_SIZE);
      size_t target_stack = (size_t)strtoull(stack_env, NULL, 0);
      if (target_stack > 0) {
        MUresult sl_rc = muCtxSetLimit(MU_LIMIT_STACK_SIZE, target_stack);
        if (shim_debug() || sl_rc != MUSA_SUCCESS) {
          fprintf(stderr,
                  "[cycles_musa_shim] muCtxSetLimit(MU_LIMIT_STACK_SIZE, %zu) (prev=%zu, get_rc=%d) -> rc=%d\n",
                  target_stack, cur_stack, (int)gl_rc, (int)sl_rc);
        }
      }
    }
  }
  if (shim_debug() || r != MUSA_SUCCESS) {
    fprintf(stderr, "[cycles_musa_shim] %s -> muModuleLoad(%s) = %d\n", caller, kpath, (int)r);
    if (r == MUSA_SUCCESS) {
      MUdeviceptr kp = 0;
      size_t sz = 0;
      MUresult gr = muModuleGetGlobal(&kp, &sz, *module, "kernel_params");
      fprintf(stderr, "[cycles_musa_shim] module kernel_params: rc=%d bytes=%zu\n", (int)gr, sz);
    }
  }
  return r;
}

MUresult cuModuleLoad(MUmodule *module, const char *fname) {
  (void)fname;
  return load_musa_kernel_override(module, "cuModuleLoad");
}

MUresult cuModuleLoadData(MUmodule *module, const void *image) {
  (void)image;
  return load_musa_kernel_override(module, "cuModuleLoadData");
}

MUresult cuModuleLoadDataEx(MUmodule *module, const void *image, unsigned int numOptions,
                            MUjit_option *options, void **optionValues) {
  (void)image;
  (void)numOptions;
  (void)options;
  (void)optionValues;
  return load_musa_kernel_override(module, "cuModuleLoadDataEx");
}

MUresult cuModuleLoadFatBinary(MUmodule *module, const void *fatCubin) {
  (void)fatCubin;
  return load_musa_kernel_override(module, "cuModuleLoadFatBinary");
}

MUresult cuModuleUnload(MUmodule hmod) {
  MUcontext cur = NULL;
  muCtxGetCurrent(&cur);
  MUcontext mod_ctx = take_mod_ctx(hmod);
  int pushed = 0;
  if (cur == NULL && mod_ctx != NULL) {
    if (muCtxPushCurrent(mod_ctx) == MUSA_SUCCESS) {
      pushed = 1;
    }
  }
  if (hmod == g_isect_main_mod && g_isect_mod != NULL) {
    MUresult ir = muModuleUnload(g_isect_mod);
    if (shim_debug() || ir != MUSA_SUCCESS) {
      fprintf(stderr, "[cycles_musa_shim] cuModuleUnload(split_isect=%p) -> %d\n",
              (void *)g_isect_mod, (int)ir);
    }
    g_isect_main_mod = NULL;
    g_isect_mod = NULL;
    g_isect_kp_dptr = 0;
    g_isect_kp_size = 0;
  }
  MUresult r = muModuleUnload(hmod);
  if (shim_debug()) {
    fprintf(stderr, "[cycles_musa_shim] cuModuleUnload(mod=%p, cur=%p, pushed=%p) -> %d\n",
            (void*)hmod, (void*)cur, pushed ? (void*)mod_ctx : NULL, (int)r);
  }
  if (pushed) {
    MUcontext popped = NULL;
    muCtxPopCurrent(&popped);
  }
  return log_ret("cuModuleUnload", r);
}

MUresult cuModuleGetFunction(MUfunction *hfunc, MUmodule hmod, const char *name) {
  MUmodule target_mod = hmod;
  int routed_isect = 0;
  if (g_isect_mod != NULL && hmod == g_isect_main_mod && is_split_intersect_kernel(name)) {
    target_mod = g_isect_mod;
    routed_isect = 1;
  }
  MUresult r = muModuleGetFunction(hfunc, target_mod, name);
  if (r == MUSA_SUCCESS && hfunc) {
    track_func_name(*hfunc, name);
  }
  if (shim_debug() || r != MUSA_SUCCESS) {
    fprintf(stderr, "[cycles_musa_shim] cuModuleGetFunction(%s%s) -> fn=%p rc=%d\n",
            name ? name : "(null)", routed_isect ? ", split=isect" : "",
            hfunc ? (void *)*hfunc : NULL, (int)r);
  }
  return r;
}

MUresult cuModuleGetGlobal_v2(MUdeviceptr *dptr, size_t *bytes, MUmodule hmod, const char *name) {
  MUresult r = muModuleGetGlobal(dptr, bytes, hmod, name);
  if (r == MUSA_SUCCESS && name && strcmp(name, "kernel_params") == 0) {
    g_kernel_params_dptr = dptr ? *dptr : 0;
    g_kernel_params_size = bytes ? *bytes : 0;
  }
  if (shim_debug() || r != MUSA_SUCCESS) {
    fprintf(stderr, "[cycles_musa_shim] cuModuleGetGlobal_v2(%s) -> rc=%d dptr=0x%llx bytes=%zu\n",
            name ? name : "(null)", (int)r, dptr ? (unsigned long long)*dptr : 0ULL,
            bytes ? *bytes : 0);
  }
  return r;
}

MUresult cuModuleGetTexRef(MUtexref *pTexRef, MUmodule hmod, const char *name) {
  return log_ret("cuModuleGetTexRef", muModuleGetTexRef(pTexRef, hmod, name));
}

MUresult cuModuleGetSurfRef(MUsurfref *pSurfRef, MUmodule hmod, const char *name) {
  return log_ret("cuModuleGetSurfRef", muModuleGetSurfRef(pSurfRef, hmod, name));
}

MUresult cuFuncGetAttribute(int *pi, MUfunction_attribute attrib, MUfunction hfunc) {
  return log_ret("cuFuncGetAttribute", muFuncGetAttribute(pi, attrib, hfunc));
}

MUresult cuFuncSetAttribute(MUfunction hfunc, MUfunction_attribute attrib, int value) {
  return log_ret("cuFuncSetAttribute", muFuncSetAttribute(hfunc, attrib, value));
}

MUresult cuFuncSetCacheConfig(MUfunction hfunc, MUfunc_cache config) {
  MUresult r = muFuncSetCacheConfig(hfunc, config);
  if (r == MUSA_ERROR_NOT_SUPPORTED) {
    if (shim_debug()) {
      fprintf(stderr, "[cycles_musa_shim] cuFuncSetCacheConfig ignored NOT_SUPPORTED on driver\n");
    }
    return MUSA_SUCCESS;
  }
  return log_ret("cuFuncSetCacheConfig", r);
}

MUresult cuFuncSetSharedMemConfig(MUfunction hfunc, MUsharedconfig config) {
  MUresult r = muFuncSetSharedMemConfig(hfunc, config);
  if (r == MUSA_ERROR_NOT_SUPPORTED) {
    if (shim_debug()) {
      fprintf(stderr, "[cycles_musa_shim] cuFuncSetSharedMemConfig ignored NOT_SUPPORTED on driver\n");
    }
    return MUSA_SUCCESS;
  }
  return log_ret("cuFuncSetSharedMemConfig", r);
}

MUresult cuOccupancyMaxActiveBlocksPerMultiprocessor(int *numBlocks, MUfunction func, int blockSize,
                                                     size_t dynamicSMemSize) {
  return log_ret("cuOccupancyMaxActiveBlocksPerMultiprocessor",
                 muOccupancyMaxActiveBlocksPerMultiprocessor(numBlocks, func, blockSize,
                                                             dynamicSMemSize));
}

MUresult cuOccupancyMaxActiveBlocksPerMultiprocessorWithFlags(int *numBlocks, MUfunction func,
                                                              int blockSize, size_t dynamicSMemSize,
                                                              unsigned int flags) {
  return log_ret("cuOccupancyMaxActiveBlocksPerMultiprocessorWithFlags",
                 muOccupancyMaxActiveBlocksPerMultiprocessorWithFlags(
                     numBlocks, func, blockSize, dynamicSMemSize, flags));
}

static int is_integrator_clamped_kernel(const char *name) {
  if (!name) return 0;
  return (strncmp(name, "kernel_gpu_integrator_intersect_", 32) == 0 ||
          strncmp(name, "kernel_gpu_integrator_shade_", 28) == 0 ||
          strcmp(name, "kernel_gpu_integrator_init_from_camera") == 0 ||
          strncmp(name, "kernel_gpu_shader_eval_", 23) == 0);
}

static int parse_block_size_env(const char *env_name, int fallback) {
  const char *e = getenv(env_name);
  if (!e || !e[0]) return fallback;
  long v = strtol(e, NULL, 10);
  if (v <= 0) return 0;
  int clamped = (int)((v / 32) * 32);
  return (clamped < 32) ? 32 : clamped;
}

static int shim_max_block_size(void) {
  static int cached = -1;
  if (cached < 0) {
    const char *e = getenv("CYCLES_MUSA_MAX_BLOCK_SIZE");
    if (!e || !e[0]) {
      cached = 128; /* Winning default for MTT S5000 (768 thr/MP = 6 blocks x 128) */
    } else {
      cached = parse_block_size_env("CYCLES_MUSA_MAX_BLOCK_SIZE", 128);
    }
  }
  return cached;
}

static int shim_kernel_block_size_cap(const char *name) {
  if (!is_integrator_clamped_kernel(name)) return 0;
  int def_cap = shim_max_block_size();
  if (strncmp(name, "kernel_gpu_integrator_intersect_", 32) == 0) {
    static int cached_isect = -2;
    if (cached_isect == -2) {
      cached_isect = parse_block_size_env("CYCLES_MUSA_ISECT_BLOCK_SIZE", -1);
    }
    return (cached_isect >= 0) ? cached_isect : def_cap;
  }
  if (strncmp(name, "kernel_gpu_integrator_shade_", 28) == 0) {
    static int cached_shade = -2;
    if (cached_shade == -2) {
      cached_shade = parse_block_size_env("CYCLES_MUSA_SHADE_BLOCK_SIZE", -1);
    }
    return (cached_shade >= 0) ? cached_shade : def_cap;
  }
  return def_cap;
}

static MUresult apply_block_size_clamp(MUfunction func, int *minGridSize, int *blockSize,
                                       size_t dynamicSMemSize, int effective_limit) {
  if (!blockSize || *blockSize <= effective_limit) return MUSA_SUCCESS;
  MUdevice dev = 0;
  MUresult dc = muCtxGetDevice(&dev);
  if (dc != MUSA_SUCCESS) return dc;
  int mp_count = 0;
  MUresult da = muDeviceGetAttribute(&mp_count, MU_DEVICE_ATTRIBUTE_MULTIPROCESSOR_COUNT, dev);
  if (da != MUSA_SUCCESS || mp_count <= 0) {
    return (da != MUSA_SUCCESS) ? da : MUSA_ERROR_INVALID_VALUE;
  }

  int start_cand = (effective_limit / 32) * 32;
  if (start_cand < 32) start_cand = 32;
  int chosen_blk = 0;
  int chosen_act = 0;
  for (int cand = start_cand; cand >= 32;) {
    int act = 0;
    MUresult rc = muOccupancyMaxActiveBlocksPerMultiprocessor(&act, func, cand, dynamicSMemSize);
    if (rc == MUSA_SUCCESS && act > 0) {
      chosen_blk = cand;
      chosen_act = act;
      break;
    }
    if (cand == 32) break;
    cand = ((cand / 2) / 32) * 32;
    if (cand < 32) cand = 32;
  }
  if (chosen_blk == 0) {
    return MUSA_ERROR_INVALID_VALUE;
  }
  *blockSize = chosen_blk;
  if (minGridSize) {
    *minGridSize = mp_count * chosen_act;
  }
  return MUSA_SUCCESS;
}

MUresult cuOccupancyMaxPotentialBlockSize(int *minGridSize, int *blockSize, MUfunction func,
                                          MUoccupancyB2DSize blockSizeToDynamicSMemSize,
                                          size_t dynamicSMemSize, int blockSizeLimit) {
  const char *fn_name = lookup_func_name(func);
  int cap = shim_kernel_block_size_cap(fn_name);
  int eff_limit = blockSizeLimit;
  if (cap > 0) {
    eff_limit = (blockSizeLimit > 0 && blockSizeLimit < cap) ? blockSizeLimit : cap;
  }
  MUresult r = muOccupancyMaxPotentialBlockSize(minGridSize, blockSize, func,
                                                blockSizeToDynamicSMemSize, dynamicSMemSize,
                                                eff_limit);
  if (r == MUSA_SUCCESS && cap > 0 && blockSize && *blockSize > eff_limit) {
    r = apply_block_size_clamp(func, minGridSize, blockSize, dynamicSMemSize, eff_limit);
  }
  if (shim_debug()) {
    fprintf(stderr,
            "[cycles_musa_shim] cuOccupancyMaxPotentialBlockSize(%s, limit=%d, eff_limit=%d, smem=%zu) -> minGrid=%d block=%d rc=%d\n",
            fn_name, blockSizeLimit, eff_limit, dynamicSMemSize,
            minGridSize ? *minGridSize : -1, blockSize ? *blockSize : -1, (int)r);
  }
  return log_ret("cuOccupancyMaxPotentialBlockSize", r);
}

MUresult cuOccupancyMaxPotentialBlockSizeWithFlags(int *minGridSize, int *blockSize, MUfunction func,
                                                   MUoccupancyB2DSize blockSizeToDynamicSMemSize,
                                                   size_t dynamicSMemSize, int blockSizeLimit,
                                                   unsigned int flags) {
  const char *fn_name = lookup_func_name(func);
  int cap = shim_kernel_block_size_cap(fn_name);
  int eff_limit = blockSizeLimit;
  if (cap > 0) {
    eff_limit = (blockSizeLimit > 0 && blockSizeLimit < cap) ? blockSizeLimit : cap;
  }
  MUresult r = muOccupancyMaxPotentialBlockSizeWithFlags(minGridSize, blockSize, func,
                                                         blockSizeToDynamicSMemSize,
                                                         dynamicSMemSize, eff_limit, flags);
  if (r == MUSA_SUCCESS && cap > 0 && blockSize && *blockSize > eff_limit) {
    r = apply_block_size_clamp(func, minGridSize, blockSize, dynamicSMemSize, eff_limit);
  }
  if (shim_debug()) {
    fprintf(stderr,
            "[cycles_musa_shim] cuOccupancyMaxPotentialBlockSizeWithFlags(%s, limit=%d, eff_limit=%d, smem=%zu, flags=0x%x) -> minGrid=%d block=%d rc=%d\n",
            fn_name, blockSizeLimit, eff_limit, dynamicSMemSize, flags,
            minGridSize ? *minGridSize : -1, blockSize ? *blockSize : -1, (int)r);
  }
  return log_ret("cuOccupancyMaxPotentialBlockSizeWithFlags", r);
}

MUresult cuLaunchKernel(MUfunction f, unsigned int gridDimX, unsigned int gridDimY,
                        unsigned int gridDimZ, unsigned int blockDimX, unsigned int blockDimY,
                        unsigned int blockDimZ, unsigned int sharedMemBytes, MUstream hStream,
                        void **kernelParams, void **extra) {
  const char *fn_name = (shim_debug() || shim_sync()) ? lookup_func_name(f) : NULL;
  int arg0 = 0, ws = -1;
  uint64_t p0 = 0;
  if (fn_name && kernelParams) {
    arg0 = kernelParams[0] ? *(const int *)kernelParams[0] : -1;
    p0 = kernelParams[0] ? *(const uint64_t *)kernelParams[0] : 0;
    if (strcmp(fn_name, "kernel_gpu_integrator_intersect_closest") == 0 ||
        strncmp(fn_name, "kernel_gpu_integrator_shade_", 28) == 0) {
      if (kernelParams[2]) ws = *(const int *)kernelParams[2];
    } else if (strncmp(fn_name, "kernel_gpu_integrator_intersect_", 32) == 0) {
      if (kernelParams[1]) ws = *(const int *)kernelParams[1];
    }
    if (shim_debug() &&
        (strcmp(fn_name, "kernel_gpu_integrator_shade_surface") == 0 ||
         strcmp(fn_name, "kernel_gpu_integrator_shade_shadow") == 0) &&
        p0 != 0 && ws > 0 && ws <= 1000000) {
      int32_t *host_idx = (int32_t *)malloc((size_t)ws * sizeof(int32_t));
      if (host_idx) {
        muStreamSynchronize(hStream);
        MUresult mr = muMemcpyDtoH(host_idx, (MUdeviceptr)p0, (size_t)ws * sizeof(int32_t));
        if (mr == MUSA_SUCCESS) {
          int32_t mn = host_idx[0], mx = host_idx[0];
          for (int i = 1; i < ws; i++) {
            if (host_idx[i] < mn) mn = host_idx[i];
            if (host_idx[i] > mx) mx = host_idx[i];
          }
          fprintf(stderr,
                  "[cycles_musa_shim] %s path_index_array(ws=%d): min=%d max=%d first8=[%d,%d,%d,%d,%d,%d,%d,%d]\n",
                  fn_name, ws, mn, mx,
                  ws > 0 ? host_idx[0] : -1, ws > 1 ? host_idx[1] : -1,
                  ws > 2 ? host_idx[2] : -1, ws > 3 ? host_idx[3] : -1,
                  ws > 4 ? host_idx[4] : -1, ws > 5 ? host_idx[5] : -1,
                  ws > 6 ? host_idx[6] : -1, ws > 7 ? host_idx[7] : -1);
        } else {
          fprintf(stderr, "[cycles_musa_shim] %s path_index_array DtoH rc=%d\n", fn_name, (int)mr);
        }
        free(host_idx);
      }
    }
  }

  MUresult r = muLaunchKernel(f, gridDimX, gridDimY, gridDimZ, blockDimX, blockDimY, blockDimZ,
                              sharedMemBytes, hStream, kernelParams, extra);
  MUresult sync_rc = MUSA_SUCCESS;
  if (r == MUSA_SUCCESS && shim_sync()) {
    sync_rc = muStreamSynchronize(hStream);
  }
  if (r != MUSA_SUCCESS || sync_rc != MUSA_SUCCESS || shim_debug()) {
    if (!fn_name) fn_name = lookup_func_name(f);
    fprintf(stderr,
            "[cycles_musa_shim] cuLaunchKernel(%s, fn=%p) grid=(%u,%u,%u) block=(%u,%u,%u) smem=%u arg0=%d p0=0x%llx ws=%d -> launch=%d sync=%d\n",
            fn_name, (void *)f, gridDimX, gridDimY, gridDimZ, blockDimX, blockDimY, blockDimZ,
            sharedMemBytes, arg0, (unsigned long long)p0, ws, (int)r, (int)sync_rc);
  }
  return (r != MUSA_SUCCESS) ? r : (shim_sync() ? sync_rc : r);
}

MUresult cuLaunchCooperativeKernel(MUfunction f, unsigned int gridDimX, unsigned int gridDimY,
                                   unsigned int gridDimZ, unsigned int blockDimX,
                                   unsigned int blockDimY, unsigned int blockDimZ,
                                   unsigned int sharedMemBytes, MUstream hStream,
                                   void **kernelParams) {
  static pfn_muLaunchCooperativeKernel fn = NULL;
  static int resolved = 0;
  if (!resolved) {
    fn = (pfn_muLaunchCooperativeKernel)dlsym(RTLD_DEFAULT, "muLaunchCooperativeKernel");
    resolved = 1;
  }
  if (!fn) {
    return unsupported("cuLaunchCooperativeKernel");
  }
  return log_ret("cuLaunchCooperativeKernel",
                 fn(f, gridDimX, gridDimY, gridDimZ, blockDimX, blockDimY, blockDimZ,
                    sharedMemBytes, hStream, kernelParams));
}

/* --------------------------------------------------------------------------
 * Streams / Events / Pointers
 * -------------------------------------------------------------------------- */

MUresult cuStreamCreate(MUstream *phStream, unsigned int Flags) {
  return log_ret("cuStreamCreate", muStreamCreate(phStream, Flags));
}

MUresult cuStreamCreateWithPriority(MUstream *phStream, unsigned int flags, int priority) {
  return log_ret("cuStreamCreateWithPriority", muStreamCreateWithPriority(phStream, flags, priority));
}

MUresult cuStreamDestroy_v2(MUstream hStream) {
  return log_ret("cuStreamDestroy_v2", muStreamDestroy(hStream));
}

MUresult cuStreamGetCtx(MUstream hStream, MUcontext *pctx) {
  return log_ret("cuStreamGetCtx", muStreamGetCtx(hStream, pctx));
}

MUresult cuStreamGetFlags(MUstream hStream, unsigned int *flags) {
  return log_ret("cuStreamGetFlags", muStreamGetFlags(hStream, flags));
}

MUresult cuStreamGetPriority(MUstream hStream, int *priority) {
  return log_ret("cuStreamGetPriority", muStreamGetPriority(hStream, priority));
}

MUresult cuStreamQuery(MUstream hStream) {
  return muStreamQuery(hStream);
}

MUresult cuStreamSynchronize(MUstream hStream) {
  return log_ret("cuStreamSynchronize", muStreamSynchronize(hStream));
}

MUresult cuStreamWaitEvent(MUstream hStream, MUevent hEvent, unsigned int Flags) {
  return log_ret("cuStreamWaitEvent", muStreamWaitEvent(hStream, hEvent, Flags));
}

MUresult cuStreamAddCallback(MUstream hStream, MUstreamCallback callback, void *userData,
                             unsigned int flags) {
  return log_ret("cuStreamAddCallback", muStreamAddCallback(hStream, callback, userData, flags));
}

MUresult cuStreamAttachMemAsync(MUstream hStream, MUdeviceptr dptr, size_t length,
                                unsigned int flags) {
  return log_ret("cuStreamAttachMemAsync", muStreamAttachMemAsync(hStream, dptr, length, flags));
}

MUresult cuStreamWaitValue32(MUstream stream, MUdeviceptr addr, uint32_t value,
                             unsigned int flags) {
  return log_ret("cuStreamWaitValue32", muStreamWaitValue32(stream, addr, value, flags));
}

MUresult cuStreamWaitValue64(MUstream stream, MUdeviceptr addr, uint64_t value,
                             unsigned int flags) {
  return log_ret("cuStreamWaitValue64", muStreamWaitValue64(stream, addr, value, flags));
}

MUresult cuStreamWriteValue32(MUstream stream, MUdeviceptr addr, uint32_t value,
                              unsigned int flags) {
  return log_ret("cuStreamWriteValue32", muStreamWriteValue32(stream, addr, value, flags));
}

MUresult cuStreamWriteValue64(MUstream stream, MUdeviceptr addr, uint64_t value,
                              unsigned int flags) {
  return log_ret("cuStreamWriteValue64", muStreamWriteValue64(stream, addr, value, flags));
}

MUresult cuEventCreate(MUevent *phEvent, unsigned int Flags) {
  return log_ret("cuEventCreate", muEventCreate(phEvent, Flags));
}

MUresult cuEventRecord(MUevent hEvent, MUstream hStream) {
  return log_ret("cuEventRecord", muEventRecord(hEvent, hStream));
}

MUresult cuEventQuery(MUevent hEvent) {
  return muEventQuery(hEvent);
}

MUresult cuEventSynchronize(MUevent hEvent) {
  return log_ret("cuEventSynchronize", muEventSynchronize(hEvent));
}

MUresult cuEventDestroy_v2(MUevent hEvent) {
  return log_ret("cuEventDestroy_v2", muEventDestroy(hEvent));
}

MUresult cuEventElapsedTime(float *pMilliseconds, MUevent hStart, MUevent hEnd) {
  return log_ret("cuEventElapsedTime", muEventElapsedTime(pMilliseconds, hStart, hEnd));
}

MUresult cuPointerGetAttribute(void *data, MUpointer_attribute attribute, MUdeviceptr ptr) {
  return log_ret("cuPointerGetAttribute", muPointerGetAttribute(data, attribute, ptr));
}

MUresult cuPointerGetAttributes(unsigned int numAttributes, MUpointer_attribute *attributes,
                                void **data, MUdeviceptr ptr) {
  return log_ret("cuPointerGetAttributes",
                 muPointerGetAttributes(numAttributes, attributes, data, ptr));
}

MUresult cuPointerSetAttribute(const void *value, MUpointer_attribute attribute, MUdeviceptr ptr) {
  return log_ret("cuPointerSetAttribute", muPointerSetAttribute(value, attribute, ptr));
}

/* --------------------------------------------------------------------------
 * Explicit Unsupported Stubs (never silently succeed)
 * -------------------------------------------------------------------------- */

#define STUB_UNSUPPORTED(name, sig) \
  MUresult name sig { return unsupported(#name); }

STUB_UNSUPPORTED(cuGetExportTable, (const void **ppExportTable, const MUuuid *pExportTableId))
STUB_UNSUPPORTED(cuLinkCreate_v2, (unsigned int n, MUjit_option *o, void **v, void **s))
STUB_UNSUPPORTED(cuLinkAddData_v2, (void *s, int t, void *d, size_t sz, const char *n, unsigned int o, MUjit_option *op, void **ov))
STUB_UNSUPPORTED(cuLinkAddFile_v2, (void *s, int t, const char *p, unsigned int o, MUjit_option *op, void **ov))
STUB_UNSUPPORTED(cuLinkComplete, (void *s, void **cubinOut, size_t *sizeOut))
STUB_UNSUPPORTED(cuLinkDestroy, (void *s))
STUB_UNSUPPORTED(cuFuncSetBlockShape, (MUfunction hfunc, int x, int y, int z))
STUB_UNSUPPORTED(cuFuncSetSharedSize, (MUfunction hfunc, unsigned int bytes))
STUB_UNSUPPORTED(cuParamSetSize, (MUfunction hfunc, unsigned int numbytes))
STUB_UNSUPPORTED(cuParamSeti, (MUfunction hfunc, int offset, unsigned int value))
STUB_UNSUPPORTED(cuParamSetf, (MUfunction hfunc, int offset, float value))
STUB_UNSUPPORTED(cuParamSetv, (MUfunction hfunc, int offset, void *ptr, unsigned int numbytes))
STUB_UNSUPPORTED(cuParamSetTexRef, (MUfunction hfunc, int texunit, MUtexref hTexRef))
STUB_UNSUPPORTED(cuLaunch, (MUfunction f))
STUB_UNSUPPORTED(cuLaunchGrid, (MUfunction f, int grid_width, int grid_height))
STUB_UNSUPPORTED(cuLaunchGridAsync, (MUfunction f, int grid_width, int grid_height, MUstream hStream))
STUB_UNSUPPORTED(cuLaunchCooperativeKernelMultiDevice, (void *params, unsigned int numDevices, unsigned int flags))
STUB_UNSUPPORTED(cuStreamBatchMemOp, (MUstream stream, unsigned int count, void *paramArray, unsigned int flags))
STUB_UNSUPPORTED(cuImportExternalMemory, (void *extMem_out, const void *memHandleDesc))
STUB_UNSUPPORTED(cuDestroyExternalMemory, (void *extMem))
STUB_UNSUPPORTED(cuExternalMemoryGetMappedBuffer, (MUdeviceptr *devPtr, void *extMem, const void *bufferDesc))
STUB_UNSUPPORTED(cuExternalMemoryGetMappedMipmappedArray, (MUmipmappedArray *mipmap, void *extMem, const void *mipmapDesc))
STUB_UNSUPPORTED(cuIpcGetEventHandle, (void *pHandle, MUevent event))
STUB_UNSUPPORTED(cuIpcOpenEventHandle, (MUevent *phEvent, const void *handle))
STUB_UNSUPPORTED(cuIpcGetMemHandle, (void *pHandle, MUdeviceptr dptr))
STUB_UNSUPPORTED(cuIpcOpenMemHandle, (MUdeviceptr *pdptr, const void *handle, unsigned int Flags))
STUB_UNSUPPORTED(cuIpcCloseMemHandle, (MUdeviceptr dptr))
STUB_UNSUPPORTED(cuGLInit, (void))
STUB_UNSUPPORTED(cuGLCtxCreate_v2, (MUcontext *pCtx, unsigned int Flags, MUdevice device))
STUB_UNSUPPORTED(cuGLGetDevices_v2, (unsigned int *pCudaDeviceCount, MUdevice *pCudaDevices, unsigned int cudaDeviceCount, int deviceList))
STUB_UNSUPPORTED(cuGLRegisterBufferObject, (unsigned int buffer))
STUB_UNSUPPORTED(cuGLMapBufferObject_v2, (MUdeviceptr *dptr, size_t *size, unsigned int buffer))
STUB_UNSUPPORTED(cuGLMapBufferObjectAsync_v2, (MUdeviceptr *dptr, size_t *size, unsigned int buffer, MUstream hStream))
STUB_UNSUPPORTED(cuGLUnmapBufferObject, (unsigned int buffer))
STUB_UNSUPPORTED(cuGLUnmapBufferObjectAsync, (unsigned int buffer, MUstream hStream))
STUB_UNSUPPORTED(cuGLUnregisterBufferObject, (unsigned int buffer))
STUB_UNSUPPORTED(cuGLSetBufferObjectMapFlags, (unsigned int buffer, unsigned int Flags))
STUB_UNSUPPORTED(cuGraphicsGLRegisterBuffer, (void **pCudaResource, unsigned int buffer, unsigned int Flags))
STUB_UNSUPPORTED(cuGraphicsGLRegisterImage, (void **pCudaResource, unsigned int image, unsigned int target, unsigned int Flags))
STUB_UNSUPPORTED(cuGraphicsMapResources, (unsigned int count, void **resources, MUstream hStream))
STUB_UNSUPPORTED(cuGraphicsUnmapResources, (unsigned int count, void **resources, MUstream hStream))
STUB_UNSUPPORTED(cuGraphicsUnregisterResource, (void *resource))
STUB_UNSUPPORTED(cuGraphicsResourceGetMappedPointer_v2, (MUdeviceptr *pDevPtr, size_t *pSize, void *resource))
STUB_UNSUPPORTED(cuGraphicsResourceSetMapFlags_v2, (void *resource, unsigned int flags))
STUB_UNSUPPORTED(cuGraphicsSubResourceGetMappedArray, (MUarray *pArray, void *resource, unsigned int arrayIndex, unsigned int mipLevel))
STUB_UNSUPPORTED(cuGraphicsResourceGetMappedMipmappedArray, (MUmipmappedArray *pMipmappedArray, void *resource))
