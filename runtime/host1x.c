/* SwitchRecomp - Copyright 2026 MZ Labs
   Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
   Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen. */
/* nvhost-nvdec / nvhost-vic (host1x channels). H.264 jobs use OpenH264 and WebM VP9 jobs use libvpx; VIC copies
   the decoded picture into the game's output surface. struct layouts and method offsets come from NVIDIA's
   open-gpu-doc (nvdec_drv.h, clc5b0.h, VIC). */
#include "rt.h"
#ifndef SWR_NO_H264
#include "wels/codec_api.h"
#endif
#ifdef SWR_HAVE_VP9
#include "vpx/vpx_decoder.h"
#include "vpx/vp8dx.h"
#endif

u64 nvmap_addr(u32 h); u64 nvmap_addr_by_id(u32 id);
u32 syncpt_read(u32 id); void syncpt_incr(u32 id); u32 syncpt_alloc(void);

/* ------------------------------------------------------------ IOVA (what the video engines see through the SMMU) */
typedef struct { u32 iova, size; u64 addr; u32 h; } IoMap;

static IoMap g_iom[1024]; static int g_niom; static u32 g_iova_next=0x10000000u; static PMutex g_hlk; static int g_hinit;

static void h_init(void){ if(!g_hinit){ pm_init(&g_hlk); g_hinit=1; } }

/* The game reads WebM through RomFS storage and then submits VP9 frame jobs to NVDEC. */
#ifdef SWR_HAVE_VP9
#define V9_FILES 64
static const char* g_v9_recent[V9_FILES];
int g_opt_video_async_retire;
void vp9_note_file(const char* path){
  if(!path || g_v9_recent[0]==path) return;
  size_t n=strlen(path); if(n<5 || strcmp(path+n-5,".webm")) return;
  h_init(); pm_lock(&g_hlk);
  int k=0; for(;k<V9_FILES-1;k++) if(g_v9_recent[k]==path || !g_v9_recent[k]) break;
  for(;k>0;k--) g_v9_recent[k]=g_v9_recent[k-1];
  g_v9_recent[0]=path; pm_unlock(&g_hlk);
  if(getenv("SWR_TRACE_VP9")) LOG("vp9 note: game opened %s\n",path);
}
#endif

static u32 iova_map(u32 h){
  u64 a=nvmap_addr(h); if(!a) a=nvmap_addr_by_id(h); if(!a) return 0;
  for(int i=0;i<g_niom;i++) if(g_iom[i].h==h && g_iom[i].addr==a) return g_iom[i].iova;
  extern u32 nvmap_size(u32 h); u32 sz=nvmap_size(h); if(!sz) sz=0x100000;
  if(g_niom>=1024) return 0;
  u32 base=g_iova_next; g_iova_next+=(sz+0xFFFFu)&~0xFFFFu; g_iova_next+=0x10000u;
  g_iom[g_niom].iova=base; g_iom[g_niom].size=sz; g_iom[g_niom].addr=a; g_iom[g_niom].h=h; g_niom++;
  return base; }

/* 40-bit iova (engines get it >>8) -> host pointer */
static u8* iova_ptr(u64 iova, u64 len){
  for(int i=0;i<g_niom;i++){ IoMap* m=&g_iom[i]; if(iova>=m->iova && iova+len<=(u64)m->iova+m->size) return GP(m->addr+(iova-m->iova)); }
  return NULL; }

/* ------------------------------------------------------------ H.264: SPS/PPS rebuilt from nvdec_h264_pic_s */
typedef struct { u8* p; u32 cap, bytes; u32 acc; int nb; } BW;

static void bw_bit(BW* w, u32 b){ w->acc=(w->acc<<1)|(b&1); if(++w->nb==8){ if(w->bytes<w->cap) w->p[w->bytes++]=(u8)w->acc; w->acc=0; w->nb=0; } }

static void bw_u(BW* w, u32 v, int n){ for(int i=n-1;i>=0;i--) bw_bit(w,(v>>i)&1); }

static void bw_ue(BW* w, u32 v){ u32 x=v+1; int n=0; while((x>>n)>1) n++; for(int i=0;i<n;i++) bw_bit(w,0); bw_u(w,x,n+1); }

static void bw_se(BW* w, i32 v){ bw_ue(w, v>0? (u32)(2*v-1) : (u32)(-2*v)); }

static void bw_trailing(BW* w){ bw_bit(w,1); while(w->nb) bw_bit(w,0); }

/* start code + emulation prevention bytes */
static u32 nal_out(u8* dst, u32 cap, u8 hdr, const u8* rbsp, u32 n){
  u32 o=0; if(cap<5) return 0; dst[o++]=0; dst[o++]=0; dst[o++]=0; dst[o++]=1; dst[o++]=hdr; int z=0;
  for(u32 i=0;i<n && o+2<cap;i++){ if(z>=2 && rbsp[i]<=3){ dst[o++]=3; z=0; } dst[o++]=rbsp[i]; z= rbsp[i]==0? z+1 : 0; }
  return o; }

static u32 rd32(const u8* p, u32 off){ u32 v; memcpy(&v,p+off,4); return v; }

static i32 sext(u32 v, int bits){ return (i32)(v<<(32-bits))>>(32-bits); }

static const u8 zz4[16]={0,1,4,8,5,2,3,6,9,12,13,10,7,11,14,15};

static const u8 zz8[64]={0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
  35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};

static void scaling_list(BW* w, const u8* raster, int n, const u8* zz){
  int last=8; for(int j=0;j<n;j++){ int v=raster[zz[j]]; int d=v-last; if(d>127) d-=256; if(d<-128) d+=256; bw_se(w,d); last=v; } }

static u32 build_headers(const u8* ps, u8* out, u32 cap){
  u8 rb[1024]; BW w; u32 o=0;
  u32 log2_poc=rd32(ps,0x58), dpoc0=rd32(ps,0x5C), fmo=rd32(ps,0x60), wmb=rd32(ps,0x64), hmb=rd32(ps,0x68);
  u32 ecm=rd32(ps,0x70), pop=rd32(ps,0x74), l0=rd32(ps,0x78), l1=rd32(ps,0x7C), dfc=rd32(ps,0x80), rpc=rd32(ps,0x84), t8=rd32(ps,0x88);
  u32 b0=rd32(ps,0xB0), b1=rd32(ps,0xB4), bl=rd32(ps,0x2D0);
  u32 mbaff=b0&1, d8=(b0>>1)&1, wp=(b0>>2)&1, cip=(b0>>3)&1, l2fn=(b0>>8)&15, cfi=(b0>>12)&3, poct=(b0>>14)&3;
  i32 qp26=sext((b0>>16)&63,6), cqo=sext((b0>>22)&31,5), cqo2=sext((b0>>27)&31,5);
  u32 wbi=b1&3, qpz=(bl>>1)&1;
  /* SPS, High profile so the PPS may use 8x8 transform / scaling lists */
  memset(&w,0,sizeof w); w.p=rb; w.cap=sizeof rb;
  bw_u(&w,100,8); bw_u(&w,0,8); bw_u(&w,51,8); bw_ue(&w,0);
  bw_ue(&w,cfi? cfi : 1); bw_ue(&w,0); bw_ue(&w,0); bw_u(&w,qpz,1); bw_u(&w,0,1);
  bw_ue(&w,l2fn); bw_ue(&w,poct);
  if(poct==0) bw_ue(&w,log2_poc);
  else if(poct==1){ bw_u(&w,dpoc0,1); bw_se(&w,0); bw_se(&w,0); bw_ue(&w,0); }
  bw_ue(&w,16); bw_u(&w,0,1);
  bw_ue(&w,wmb? wmb-1 : 0); bw_ue(&w, fmo? (hmb? hmb-1 : 0) : (hmb/2? hmb/2-1 : 0));
  bw_u(&w,fmo,1); if(!fmo) bw_u(&w,mbaff,1);
  bw_u(&w,d8,1); bw_u(&w,0,1); bw_u(&w,0,1); bw_trailing(&w);
  o+=nal_out(out+o,cap-o,0x67,rb,w.bytes);
  /* PPS, scaling matrices taken from the pic setup */
  memset(&w,0,sizeof w); w.p=rb; w.cap=sizeof rb;
  bw_ue(&w,0); bw_ue(&w,0); bw_u(&w,ecm,1); bw_u(&w,pop,1); bw_ue(&w,0);
  bw_ue(&w,l0); bw_ue(&w,l1); bw_u(&w,wp,1); bw_u(&w,wbi,2); bw_se(&w,qp26); bw_se(&w,0); bw_se(&w,cqo);
  bw_u(&w,dfc,1); bw_u(&w,cip,1); bw_u(&w,rpc,1);
  bw_u(&w,t8,1); bw_u(&w,1,1);
  for(int i=0;i<6;i++){ bw_u(&w,1,1); scaling_list(&w,ps+0x1C0+i*16,16,zz4); }
  if(t8) for(int i=0;i<2;i++){ bw_u(&w,1,1); scaling_list(&w,ps+0x220+i*64,64,zz8); }
  bw_se(&w,cqo2); bw_trailing(&w);
  o+=nal_out(out+o,cap-o,0x68,rb,w.bytes);
  return o; }

/* ------------------------------------------------------------ decoder and the last picture */
#ifndef SWR_NO_H264
static ISVCDecoder* g_dec;
#endif
static u8* g_fy; static u8* g_fuv; static u32 g_fw, g_fh, g_fcap, g_fuv_cap; static u32 g_vframes;

/* ------------------------------------------------------------ NVDEC hardware: libcuda + libnvcuvid, dlopen'd so the
   runtime keeps running (and falls back to OpenH264) where the NVIDIA driver is missing. Struct layouts follow
   NVIDIA's cuviddec.h/nvcuvid.h (NVDECAPI 13): the parser fills CUVIDPICPARAMS (SPS/PPS, DPB, POC, slices) and we
   decode on the GPU's NVDEC engine, then copy the mapped NV12 picture into g_fy/g_fuv like the CPU path does. */
#ifndef SWR_NO_CUH264
#ifdef _WIN32
#include <windows.h>
#define HWAPI __stdcall
static void* hw_lib(const char* n){ return (void*)LoadLibraryA(n); }
static void* hw_sym(void* h, const char* n){ return (void*)GetProcAddress(h, n); }
#else
#include <dlfcn.h>
#define HWAPI
static void* hw_lib(const char* n){ return dlopen(n, RTLD_NOW|RTLD_LOCAL); }
static void* hw_sym(void* h, const char* n){ return dlsym(h, n); }
#endif
typedef int CUresult; typedef int CUdevice; typedef void* CUcontext; typedef void* CUstream; typedef unsigned long long CUdeviceptr;
enum { HW_CODEC_H264=4, HW_CHROMA_420=1, HW_CREATE_PREFERCUVID=0x04, HW_SURFACE_NV12=0, HW_DEINT_WEAVE=0 };
typedef struct _CUVIDDECODECREATEINFO {
  unsigned long ulWidth, ulHeight, ulNumDecodeSurfaces;
  int CodecType, ChromaFormat;
  unsigned long ulCreationFlags, bitDepthMinus8, ulIntraDecodeOnly, ulMaxWidth, ulMaxHeight, Reserved1;
  struct { short left, top, right, bottom; } display_area;
  int OutputFormat, DeinterlaceMode;
  unsigned long ulTargetWidth, ulTargetHeight, ulNumOutputSurfaces;
  void* vidLock;
  struct { short left, top, right, bottom; } target_rect;
  unsigned long enableHistogram, enableDecodeFeatures, Reserved2[3];
} CUVIDDECODECREATEINFO;
typedef struct _CUVIDH264DPBENTRY { int PicIdx, FrameIdx, is_long_term, not_existing, used_for_reference, FieldOrderCnt[2]; } CUVIDH264DPBENTRY;
typedef struct _CUVIDH264MVCEXT {
  int num_views_minus1, view_id; unsigned char inter_view_flag, num_inter_view_refs_l0, num_inter_view_refs_l1, MVCReserved8Bits;
  int InterViewRefsL0[16], InterViewRefsL1[16];
} CUVIDH264MVCEXT;
typedef struct _CUVIDH264SVCEXT {
  unsigned char profile_idc, level_idc, DQId, DQIdMax, disable_inter_layer_deblocking_filter_idc, ref_layer_chroma_phase_y_plus1;
  signed char inter_layer_slice_alpha_c0_offset_div2, inter_layer_slice_beta_offset_div2;
  unsigned short DPBEntryValidFlag;
  unsigned char inter_layer_deblocking_filter_control_present_flag, extended_spatial_scalability_idc, adaptive_tcoeff_level_prediction_flag,
    slice_header_restriction_flag, chroma_phase_x_plus1_flag, chroma_phase_y_plus1, tcoeff_level_prediction_flag, constrained_intra_resampling_flag,
    ref_layer_chroma_phase_x_plus1_flag, store_ref_base_pic_flag, Reserved8BitsA, Reserved8BitsB;
  short scaled_ref_layer_left_offset, scaled_ref_layer_top_offset, scaled_ref_layer_right_offset, scaled_ref_layer_bottom_offset;
  unsigned short Reserved16Bits;
  struct _CUVIDPICPARAMS *pNextLayer; int bRefBaseLayer;
} CUVIDH264SVCEXT;
typedef struct _CUVIDH264PICPARAMS {
  int log2_max_frame_num_minus4, pic_order_cnt_type, log2_max_pic_order_cnt_lsb_minus4, delta_pic_order_always_zero_flag, frame_mbs_only_flag,
    direct_8x8_inference_flag, num_ref_frames;
  unsigned char residual_colour_transform_flag, bit_depth_luma_minus8, bit_depth_chroma_minus8, qpprime_y_zero_transform_bypass_flag;
  int entropy_coding_mode_flag, pic_order_present_flag, num_ref_idx_l0_active_minus1, num_ref_idx_l1_active_minus1, weighted_pred_flag,
    weighted_bipred_idc, pic_init_qp_minus26, deblocking_filter_control_present_flag, redundant_pic_cnt_present_flag, transform_8x8_mode_flag,
    MbaffFrameFlag, constrained_intra_pred_flag, chroma_qp_index_offset, second_chroma_qp_index_offset, ref_pic_flag, frame_num;
  int CurrFieldOrderCnt[2];
  CUVIDH264DPBENTRY dpb[16];
  unsigned char WeightScale4x4[6][16], WeightScale8x8[2][64];
  unsigned char fmo_aso_enable, num_slice_groups_minus1, slice_group_map_type;
  signed char pic_init_qs_minus26;
  unsigned int slice_group_change_rate_minus1;
  union { unsigned long long slice_group_map_addr; const unsigned char* pMb2SliceGroupMap; } fmo;
  unsigned int Reserved[12];
  union { CUVIDH264MVCEXT mvcext; CUVIDH264SVCEXT svcext; };
} CUVIDH264PICPARAMS;
typedef struct _CUVIDPICPARAMS {
  int PicWidthInMbs, FrameHeightInMbs, CurrPicIdx, field_pic_flag, bottom_field_flag, second_field;
  unsigned int nBitstreamDataLen;
  const unsigned char* pBitstreamData;
  unsigned int nNumSlices;
  const unsigned int* pSliceDataOffsets;
  int ref_pic_flag, intra_pic_flag;
  long long timestamp;
  unsigned int Reserved[28];
  union { CUVIDH264PICPARAMS h264; unsigned int CodecReserved[1024]; } CodecSpecific;
} CUVIDPICPARAMS;
typedef struct _CUVIDPARSERDISPINFO { int picture_index, progressive_frame, top_field_first, repeat_first_field; long long timestamp; } CUVIDPARSERDISPINFO;
typedef struct _CUVIDPARSERPARAMS {
  int CodecType;
  unsigned int ulMaxNumDecodeSurfaces, ulClockRate, ulErrorThreshold, ulMaxDisplayDelay, uReserved1[5];
  void* pUserData;
  int (HWAPI *pfnSequenceCallback)(void*, void*);
  int (HWAPI *pfnDecodePicture)(void*, CUVIDPICPARAMS*);
  int (HWAPI *pfnDisplayPicture)(void*, CUVIDPARSERDISPINFO*);
  void* pvReserved2[7];
  void* pExtVideoInfo;
} CUVIDPARSERPARAMS;
typedef struct _CUVIDSOURCEDATAPACKET { unsigned long flags, payload_size; const unsigned char* payload; long long timestamp; } CUVIDSOURCEDATAPACKET;
typedef struct _CUVIDPROCPARAMS {
  int progressive_frame, second_field, top_field_first, unpaired_field;
  unsigned int reserved_flags, reserved_zero;
  unsigned long long raw_input_dptr;
  unsigned int raw_input_pitch, raw_input_format;
  unsigned long long raw_output_dptr;
  unsigned int raw_output_pitch, Reserved1;
  CUstream output_stream;
  unsigned int Reserved[46];
  unsigned long long histogram_dptr;
  void* pCuvidProcExt;
} CUVIDPROCPARAMS;

static struct {
  void* cuda; void* cuvid;
  CUresult (HWAPI *cuInit)(unsigned);
  CUresult (HWAPI *cuDeviceGet)(CUdevice*, int);
  CUresult (HWAPI *cuCtxCreate)(CUcontext*, unsigned, CUdevice);
  CUresult (HWAPI *cuMemcpyDtoH)(void*, CUdeviceptr, unsigned long long);
  CUresult (HWAPI *create_decoder)(void**, CUVIDDECODECREATEINFO*);
  CUresult (HWAPI *destroy_decoder)(void*);
  CUresult (HWAPI *decode_picture)(void*, CUVIDPICPARAMS*);
  CUresult (HWAPI *map_video_frame)(void*, int, CUdeviceptr*, unsigned*, CUVIDPROCPARAMS*);
  CUresult (HWAPI *unmap_video_frame)(void*, CUdeviceptr);
  CUresult (HWAPI *create_parser)(void**, CUVIDPARSERPARAMS*);
  CUresult (HWAPI *parse_video_data)(void*, CUVIDSOURCEDATAPACKET*);
} hw;
static void* hw_dec; static void* hw_parser; static CUcontext hw_ctx; static int hw_tried, hw_fail;
static unsigned hw_w, hw_h; static int hw_out_idx; static unsigned long long hw_pic;

/* pipelined: decode_picture kicks the GPU off and the picture is mapped+copied two jobs later, so the map wait is
   already satisfied and the frame loop never stalls on NVDEC latency (that busy-wait was the stutter) */
typedef struct { int pic_idx; unsigned w, h; } HwPipe;
static HwPipe g_pipe[16]; static int g_pipe_n, g_pipe_head;

static void hw_map_copy(int pic_idx, unsigned w, unsigned h){
  CUdeviceptr ptr=0; unsigned pitch=0; CUVIDPROCPARAMS prm; memset(&prm,0,sizeof prm);
  prm.progressive_frame=1;
  if(hw.map_video_frame(hw_dec,pic_idx,&ptr,&pitch,&prm)) return;
  u32 need=w*h; if(g_fcap<need){ free(g_fy); free(g_fuv); g_fy=malloc(need); g_fuv=malloc(need/2+w+16); g_fuv_cap=need/2+w+16; g_fcap=need; }
  if(!g_fy || !g_fuv){ hw.unmap_video_frame(hw_dec,ptr); return; }
  if(pitch==w){   /* tight NV12: two bulk copies instead of one per row */
    hw.cuMemcpyDtoH(g_fy, ptr, (unsigned long long)w*h);
    hw.cuMemcpyDtoH(g_fuv, ptr+(u64)pitch*h, (unsigned long long)w*(h/2));
  } else {
    for(u32 r=0;r<h;r++) hw.cuMemcpyDtoH(g_fy+(u64)r*w, ptr+(u64)r*pitch, w);
    CUdeviceptr uv=ptr+(u64)pitch*h;
    for(u32 r=0;r<h/2;r++) hw.cuMemcpyDtoH(g_fuv+(u64)r*w, uv+(u64)r*pitch, w);
  }
  g_fw=w; g_fh=h; g_vframes++; hw_pic++;
  hw.unmap_video_frame(hw_dec,ptr);
}

static int HWAPI hw_decode_cb(void* u, CUVIDPICPARAMS* pp){
  (void)u;
  if(!hw_dec) return 1;                                        /* decoder creation failed; the job reports no picture */
  pp->CurrPicIdx=hw_out_idx; hw_out_idx=(hw_out_idx+1)&3;      /* 4 output surfaces */
  hw.decode_picture(hw_dec,pp);                                /* async kick-off; mapped two jobs later */
  int slot=(g_pipe_head+g_pipe_n)&15;
  g_pipe[slot].pic_idx=pp->CurrPicIdx;
  g_pipe[slot].w=(unsigned)pp->PicWidthInMbs*16; g_pipe[slot].h=(unsigned)pp->FrameHeightInMbs*16;
  if(g_pipe_n<16) g_pipe_n++; else g_pipe_head=(g_pipe_head+1)&15;
  return 1;
}

static int HWAPI hw_seq_cb(void* u, void* fmt){
  (void)u; (void)fmt;
  return 1;
}

/* first use: bring up CUDA on the chosen device (0 = the GPU rendering the game) and the cuvid parser + decoder */
static int hw_init(void){
  if(hw_parser) return 1;
  if(hw_tried) return hw_fail? 0 : (hw_parser? 1 : 0);
  hw_tried=1;
  const char* dev_e=getenv("SWR_CUDA_DEV"); int devn=dev_e? atoi(dev_e) : 0;
  hw.cuvid=hw_lib("libnvcuvid.so.1");
#ifdef _WIN32
  if(!hw.cuvid) hw.cuvid=hw_lib("nvcuvid.dll");
  hw.cuda=hw_lib("nvcuda.dll");
#else
  if(!hw.cuvid) hw.cuvid=hw_lib("libnvcuvid.so");
  hw.cuda=hw_lib("libcuda.so.1"); if(!hw.cuda) hw.cuda=hw_lib("libcuda.so");
#endif
  if(!hw.cuvid || !hw.cuda){ hw_fail=1; LOG("video: no NVIDIA video libraries (libnvcuvid/libcuda), H.264 stays on the CPU\n"); return 0; }
  void** f[]={ (void**)&hw.cuInit,(void**)&hw.cuDeviceGet,(void**)&hw.cuCtxCreate,(void**)&hw.cuMemcpyDtoH,
               (void**)&hw.create_decoder,(void**)&hw.destroy_decoder,(void**)&hw.decode_picture,(void**)&hw.map_video_frame,
               (void**)&hw.unmap_video_frame,(void**)&hw.create_parser,(void**)&hw.parse_video_data };
  const char* n[]={ "cuInit","cuDeviceGet","cuCtxCreate_v2","cuMemcpyDtoH_v2",
                    "cuvidCreateDecoder","cuvidDestroyDecoder","cuvidDecodePicture","cuvidMapVideoFrame64",
                    "cuvidUnmapVideoFrame64","cuvidCreateVideoParser","cuvidParseVideoData" };
  for(unsigned i=0;i<sizeof f/sizeof f[0];i++){ *f[i]=hw_sym(hw.cuda? hw.cuda : hw.cuvid, n[i]); if(!*f[i]) *f[i]=hw_sym(hw.cuvid,n[i]); if(!*f[i]) *f[i]=hw_sym(hw.cuda,n[i]); }
  if(!hw.cuInit || !hw.cuDeviceGet || !hw.cuCtxCreate || !hw.cuMemcpyDtoH || !hw.create_decoder || !hw.decode_picture ||
     !hw.map_video_frame || !hw.unmap_video_frame || !hw.create_parser || !hw.parse_video_data){
    hw_fail=1; LOG("video: NVIDIA video libraries missing entries, H.264 stays on the CPU\n"); return 0; }
  CUdevice dev; if(hw.cuInit(0) || hw.cuDeviceGet(&dev,devn)){ hw_fail=1; LOG("video: CUDA init failed on device %d, H.264 stays on the CPU\n",devn); return 0; }
  if(hw.cuCtxCreate(&hw_ctx,0,dev)){ hw_fail=1; LOG("video: CUDA context failed, H.264 stays on the CPU\n"); return 0; }
  CUVIDPARSERPARAMS pp; memset(&pp,0,sizeof pp);
  pp.CodecType=HW_CODEC_H264; pp.ulMaxNumDecodeSurfaces=16; pp.ulErrorThreshold=100; pp.ulMaxDisplayDelay=0;
  pp.pfnSequenceCallback=hw_seq_cb; pp.pfnDecodePicture=hw_decode_cb;
  if(hw.create_parser(&hw_parser,&pp)){ hw_fail=1; LOG("video: cuvid parser failed, H.264 stays on the CPU\n"); return 0; }
  LOG("video: NVDEC hardware decoder ready (CUDA device %d, H.264 on the GPU)\n",devn);
  return 1;
}

/* (re)create the decoder for the stream's coded size; called from the first job so the size is known */
static void hw_decoder(unsigned w, unsigned h){
  if(hw_dec && hw_w==w && hw_h==h) return;
  if(hw_dec){ hw.destroy_decoder(hw_dec); hw_dec=NULL; }
  CUVIDDECODECREATEINFO ci; memset(&ci,0,sizeof ci);
  ci.ulWidth=w; ci.ulHeight=h; ci.ulNumDecodeSurfaces=16;
  ci.CodecType=HW_CODEC_H264; ci.ChromaFormat=HW_CHROMA_420; ci.ulCreationFlags=HW_CREATE_PREFERCUVID;
  ci.OutputFormat=HW_SURFACE_NV12; ci.DeinterlaceMode=HW_DEINT_WEAVE;
  ci.ulTargetWidth=w; ci.ulTargetHeight=h; ci.ulNumOutputSurfaces=4;
  if(hw.create_decoder(&hw_dec,&ci)){ static int said; if(said<3){ said++; LOG("video: cuvid decoder %ux%u failed (%x)\n",w,h,0); } hw_w=w; hw_h=h; return; }
  hw_w=w; hw_h=h;
  LOG("video: NVDEC decoder for %ux%u H.264 on the GPU\n",w,h);
}
#endif /* SWR_NO_CUH264 */

static int g_dec_fail;
/* Keep VP9 pictures associated with their NVDEC output surface so VIC reads the right frame. */
#ifdef SWR_HAVE_VP9
typedef struct { u64 luma,display,used,owner; u8* y,*uv; u32 w,h,cap,frame; } DecodedSurface;
static DecodedSurface decoded_surfaces[32]; static u64 decoded_clock;
static void decoded_surface_save(u32* r,u64 owner,u32 frame,int cached){
  u64 luma=(u64)r[0x43c/4]<<8, display=(u64)r[0x428/4]<<8;
  if(!luma) luma=display;
  if(!luma || !g_fw || !g_fh || !g_fy || !g_fuv) return;
  u8* sy=g_fy,*suv=g_fuv; u32 w=g_fw,h=g_fh;
  if(cached){ DecodedSurface* prior=NULL;
    for(int i=0;i<32;i++) if(decoded_surfaces[i].used && decoded_surfaces[i].owner==owner){
      if(decoded_surfaces[i].frame==frame){ prior=&decoded_surfaces[i]; break; }
      if(!prior || decoded_surfaces[i].used>prior->used) prior=&decoded_surfaces[i];
    }
    if(!prior) return; sy=prior->y; suv=prior->uv; w=prior->w; h=prior->h;
  }
  int k=-1; for(int i=0;i<32;i++) if(decoded_surfaces[i].luma==luma){ k=i; break; }
  if(k<0){ k=0; for(int i=1;i<32;i++) if(decoded_surfaces[i].used<decoded_surfaces[k].used) k=i; }
  DecodedSurface* d=&decoded_surfaces[k]; u32 need=w*h;
  if(d->cap<need){ u8* y=malloc(need),*uv=malloc(need/2+w+16); if(!y || !uv){ free(y); free(uv); return; }
    free(d->y); free(d->uv); d->y=y; d->uv=uv; d->cap=need; }
  d->luma=luma; d->display=display; d->w=w; d->h=h; d->owner=owner; d->frame=frame; d->used=++decoded_clock;
  if(d->y!=sy) memcpy(d->y,sy,need);
  if(d->uv!=suv) memcpy(d->uv,suv,(size_t)w*((h+1)/2));
}
static DecodedSurface* decoded_surface_find(u64 luma){
  if(!luma) return NULL;
  for(int i=0;i<32;i++) if(decoded_surfaces[i].used && (decoded_surfaces[i].luma==luma || decoded_surfaces[i].display==luma)) return &decoded_surfaces[i];
  return NULL;
}
#endif
static u8 g_last_hdr[512]; static u32 g_last_hdr_n;

#ifndef SWR_NO_CUH264
static int g_hw_on;   /* the NVDEC hardware path decoded the first picture */
#endif

static int dec_open(void){
#ifndef SWR_NO_CUH264
  const char* hw_e=getenv("SWR_HW_NVDEC");
  if(!hw_e || atoi(hw_e)){            /* default: decode on the GPU's NVDEC engine, CPU only when asked off or unavailable */
    if(hw_init()){ g_hw_on=1; return 1; }
  }
#endif
#ifdef SWR_NO_H264
  if(!g_dec_fail){ g_dec_fail=1; LOG("video: this build has no H.264 decoder (the game's videos stay black)\n"); } return 0;
#else
  if(g_dec) return 1; if(g_dec_fail) return 0;
  if(WelsCreateDecoder(&g_dec) || !g_dec){ g_dec_fail=1; LOG("video: OpenH264 decoder could not be created\n"); return 0; }
  SDecodingParam p; memset(&p,0,sizeof p); p.sVideoProperty.eVideoBsType=VIDEO_BITSTREAM_AVC; p.eEcActiveIdc=ERROR_CON_SLICE_COPY;
  if((*g_dec)->Initialize(g_dec,&p)){ g_dec_fail=1; LOG("video: OpenH264 decoder initialize failed\n"); return 0; }
  LOG("video: H.264 decoder ready (OpenH264, NVDEC jobs are decoded on the CPU)\n"); return 1;
#endif
}

#ifndef SWR_NO_H264
static void keep_frame(unsigned char** pl, SBufferInfo* bi){
  u32 w=(u32)bi->UsrData.sSystemBuffer.iWidth, h=(u32)bi->UsrData.sSystemBuffer.iHeight; int sy=bi->UsrData.sSystemBuffer.iStride[0], sc=bi->UsrData.sSystemBuffer.iStride[1];
  if(!w || !h || w>4096 || h>4096) return;
  u32 need=w*h; if(g_fcap<need){ free(g_fy); free(g_fuv); g_fy=malloc(need); g_fuv=malloc(need/2+w+16); g_fuv_cap=need/2+w+16; g_fcap=need; }
  if(!g_fy || !g_fuv) return;
  for(u32 y=0;y<h;y++) memcpy(g_fy+(u64)y*w,pl[0]+(u64)y*sy,w);
  for(u32 y=0;y<h/2;y++){ u8* d=g_fuv+(u64)y*w; const u8* u=pl[1]+(u64)y*sc; const u8* v=pl[2]+(u64)y*sc; for(u32 x=0;x<w/2;x++){ d[2*x]=u[x]; d[2*x+1]=v[x]; } }
  g_fw=w; g_fh=h; g_vframes++; }
#endif

#ifdef SWR_HAVE_VP9
#define SWR_NATIVE_VIDEO_RETIRE 1
#include "vp9video.inc"
#endif

/* SET_CODEC_ID is method 0x80 (byte 0x200): 3 H.264, 5 VP8, 7 H.265, 9 VP9. Unsupported codecs finish with a
   clean status and no picture so the game can continue past the movie. */
static void nvdec_other(u32* r, u32 codec){
  u64 ps_iova=(u64)r[0x404/4]<<8, st_iova=(u64)r[0x424/4]<<8;
  u8* ps=iova_ptr(ps_iova,0x80); u8* sp= st_iova? iova_ptr(st_iova,16) : NULL;
  u32 w=0, h=0;
  if(ps && codec==9){ w=(u32)(u16)rd32(ps,0x60); h=(u32)(rd32(ps,0x60)>>16); }   /* Vp9PictureInfo current_frame_size */
  u32 mbs= (w && h)? ((w+15)/16)*((h+15)/16) : 1;
  if(sp){ u32 v[4]={ mbs, 0, 100000, 0 }; memcpy(sp,v,16); }
  { static int said; if(!said){ said=1; LOG("video: the game plays an unsupported %s movie (%ux%u), it stays black\n",
      codec==9? "VP9" : codec==5? "VP8" : codec==7? "H.265" : "non-H.264",w,h); } } }

static void nvdec_execute(u32* r){
  u32 codec=r[0x200/4];
#ifdef SWR_HAVE_VP9
  if(vp9_job(r,r[0x400/4]&0xF)) return;
#endif
  if(codec && codec!=3){ nvdec_other(r,codec); return; }
  if(!dec_open()) return;
#ifndef SWR_NO_H264
  u64 ps_iova=(u64)r[0x404/4]<<8, bs_iova=(u64)r[0x408/4]<<8;
  u8* ps=iova_ptr(ps_iova,0x300); if(!ps){ static int said; if(said<4){ said++; LOG("video: NVDEC picture setup at iova %llx not mapped\n",(unsigned long long)ps_iova); } return; }
  u32 slen=rd32(ps,0x48); if(!slen || slen>(16u<<20)) return;
  u8* bs=iova_ptr(bs_iova,slen); if(!bs){ static int said; if(said<4){ said++; LOG("video: NVDEC bitstream at iova %llx (%u bytes) not mapped\n",(unsigned long long)bs_iova,slen); } return; }
  u8 hdr[512]; u32 hn=build_headers(ps,hdr,sizeof hdr);
  static u8* buf; static u32 bcap; u32 need=hn+slen+8; if(bcap<need){ buf=realloc(buf,need); bcap=need; }
  u32 o=0;
  if(hn!=g_last_hdr_n || memcmp(hdr,g_last_hdr,hn)){ memcpy(buf,hdr,hn); o=hn; memcpy(g_last_hdr,hdr,hn); g_last_hdr_n=hn; }
  if(bs[0]==0 && bs[1]==0 && (bs[2]==1 || (bs[2]==0 && bs[3]==1))){ memcpy(buf+o,bs,slen); o+=slen; }
  else {
    /* mp4 style 4 byte BE lengths -> start codes, if not just put one in front */
    u32 p=0, ok=1; while(p+4<=slen){ u32 L=((u32)bs[p]<<24)|((u32)bs[p+1]<<16)|((u32)bs[p+2]<<8)|bs[p+3]; if(!L || (u64)p+4+L>slen || (bs[p+4]&0x80)){ ok=0; break; }   /* 64-bit: a huge L must not wrap past the check */ p+=4+L; }
    if(ok && p==slen){ static u8* t; static u32 tc; if(tc<slen+64){ t=realloc(t,slen+64); tc=slen+64; } (void)t;
      if(bcap<o+slen+slen/4+16){ bcap=o+slen+slen/4+16; buf=realloc(buf,bcap); }
      for(p=0;p<slen;){ u32 L=((u32)bs[p]<<24)|((u32)bs[p+1]<<16)|((u32)bs[p+2]<<8)|bs[p+3]; buf[o++]=0; buf[o++]=0; buf[o++]=0; buf[o++]=1; memcpy(buf+o,bs+p+4,L); o+=L; p+=4+L; } }
    else { buf[o++]=0; buf[o++]=0; buf[o++]=1; memcpy(buf+o,bs,slen); o+=slen; } }
  int st;
#ifndef SWR_NO_CUH264
  if(g_hw_on){
    hw_decoder(rd32(ps,0x64)*16, rd32(ps,0x68)*16);
    CUVIDSOURCEDATAPACKET pkt; memset(&pkt,0,sizeof pkt);
    pkt.flags=0x08;                       /* CUVID_PKT_ENDOFPICTURE: this job carries exactly one picture */
    pkt.payload_size=o; pkt.payload=buf;
    st=hw.parse_video_data(hw_parser,&pkt);
    while(g_pipe_n>2){   /* keep two pictures in flight, retire the oldest into g_fy/g_fuv for VIC */
      hw_map_copy(g_pipe[g_pipe_head].pic_idx, g_pipe[g_pipe_head].w, g_pipe[g_pipe_head].h);
      g_pipe_head=(g_pipe_head+1)&15; g_pipe_n--;
    }
  } else
#endif
  {
    unsigned char* pl[3]={0,0,0}; SBufferInfo bi; memset(&bi,0,sizeof bi);
    DECODING_STATE ds=(*g_dec)->DecodeFrameNoDelay(g_dec,buf,(int)o,pl,&bi);
    st=ds;
    if(bi.iBufferStatus==1 && pl[0]) keep_frame(pl,&bi);
  }
  /* nvdec_status_s at method 0x424. players check it, a status of all zeros means the frame failed */
  { u64 st_iova=(u64)r[0x424/4]<<8; u8* sp= st_iova? iova_ptr(st_iova,16) : NULL;
    if(sp){ u32 mbs=rd32(ps,0x64)*rd32(ps,0x68); u32 v[4]={ st? 0 : mbs, st? mbs : 0, 100000, st? 1 : 0 }; memcpy(sp,v,16); } }
  { static u32 njobs; njobs++; if(njobs%120==0) LOG("video: %u NVDEC jobs so far, %u pictures decoded\n",njobs,g_vframes); }
  { static int said; if(said<3 || (st && said<8)){ said++; LOG("video: NVDEC H.264 job: %ux%u MBs, %u bytes, decoder state %x, picture %s (%ux%u)\n",rd32(ps,0x64),rd32(ps,0x68),slen,(unsigned)st, st? "failed" : "out",g_fw,g_fh); } }
#endif
}

/* VIC output surface config, u64 at config(0x708)+0x20:
   0-6 format (0x1F A8B8G8R8, 0x20 A8R8G8B8, 0x44 NV12), 11-14 bl kind, 15-18 block height log2,
   32-45 width-1, 46-59 height-1 */
u64 bl_offset(u32 x_bytes, u32 y, u32 z, u32 width_bytes, u32 height, u32 bh_log2, u32 bd_log2);

static u8 clamp8(int v){ return v<0? 0 : v>255? 255 : (u8)v; }

#if defined(__x86_64__) || defined(_M_X64)
#include <emmintrin.h>

/* Scale pairs in 32-bit lanes so the limited-range BT.601 sums cannot wrap
   before rounding. Return eight channels clipped to unsigned bytes. */
static __m128i vic_channel(__m128i y, __m128i uv, u32 coefficients, __m128i add_lo, __m128i add_hi){
  __m128i coeff=_mm_set1_epi32((i32)coefficients);
  __m128i lo=_mm_madd_epi16(_mm_unpacklo_epi16(y,uv),coeff);
  __m128i hi=_mm_madd_epi16(_mm_unpackhi_epi16(y,uv),coeff);
  lo=_mm_srai_epi32(_mm_add_epi32(lo,add_lo),8);
  hi=_mm_srai_epi32(_mm_add_epi32(hi,add_hi),8);
  return _mm_packus_epi16(_mm_packs_epi32(lo,hi),_mm_setzero_si128());
}
#endif

static void vic_rgba_row(u8* row, const u8* y_plane, const u8* uv, u32 width, int rgba){
  u32 x=0;
#if defined(__x86_64__) || defined(_M_X64)
  const __m128i zero=_mm_setzero_si128(), round=_mm_set1_epi32(128);
  const __m128i bias=_mm_set1_epi16(128), byte_mask=_mm_set1_epi16(255);
  for(;x+8<=width;x+=8){
    __m128i y=_mm_loadl_epi64((const __m128i*)(y_plane+x));
    __m128i chroma=_mm_loadl_epi64((const __m128i*)(uv+x));
    y=_mm_sub_epi16(_mm_unpacklo_epi8(y,zero),_mm_set1_epi16(16));
    __m128i u=_mm_sub_epi16(_mm_and_si128(chroma,byte_mask),bias);
    __m128i v=_mm_sub_epi16(_mm_srli_epi16(chroma,8),bias);
    u=_mm_unpacklo_epi16(u,u); v=_mm_unpacklo_epi16(v,v);
    const __m128i u_green=_mm_set1_epi32(0xFF9C); /* -100 * U */
    __m128i g_lo=_mm_add_epi32(round,_mm_madd_epi16(_mm_unpacklo_epi16(u,zero),u_green));
    __m128i g_hi=_mm_add_epi32(round,_mm_madd_epi16(_mm_unpackhi_epi16(u,zero),u_green));
    __m128i red=vic_channel(y,v,(409u<<16)|298u,round,round);
    __m128i green=vic_channel(y,v,((u32)(u16)-208<<16)|298u,g_lo,g_hi);
    __m128i blue=vic_channel(y,u,(516u<<16)|298u,round,round);
    __m128i first=_mm_unpacklo_epi8(rgba? red : blue,green);
    __m128i second=_mm_unpacklo_epi8(rgba? blue : red,_mm_set1_epi8(-1));
    _mm_storeu_si128((__m128i*)(row+x*4),_mm_unpacklo_epi16(first,second));
    _mm_storeu_si128((__m128i*)(row+x*4+16),_mm_unpackhi_epi16(first,second));
  }
#endif
  for(;x<width;x++){
    int c=((int)y_plane[x]-16)*298, d=(int)uv[x&~1u]-128, e=(int)uv[(x&~1u)+1]-128;
    u8* o=row+x*4;
    o[rgba? 0 : 2]=clamp8((c+409*e+128)>>8);
    o[1]=clamp8((c-100*d-208*e+128)>>8);
    o[rgba? 2 : 0]=clamp8((c+516*d+128)>>8);
    o[3]=255;
  }
}

static void vic_put(u8* base, u64 off, const u8* src, u32 n, u64 lim){ if(off+n<=lim) memcpy(base+off,src,n); }
void gpu_note_ext_write(const void* p, u64 len);   /* textures over a VIC output are checked again on their next use */

static void vic_execute(u32* r){
  if(!g_vframes) return;
#ifdef SWR_HAVE_VP9
  u8* fy=g_fy; u8* fuv=g_fuv; u32 fw=g_fw, fh=g_fh;
  DecodedSurface* picture=decoded_surface_find((u64)r[0x400/4]<<8);
  if(picture){ fy=picture->y; fuv=picture->uv; fw=picture->w; fh=picture->h; }
#else
  u8* fy=g_fy; u8* fuv=g_fuv; u32 fw=g_fw, fh=g_fh;
#endif
  { static u32 nv; nv++; if(nv%120==0) LOG("video: %u VIC jobs so far\n",nv); }
  u64 ly=(u64)r[0x720/4]<<8, lc=(u64)r[0x724/4]<<8, cfg_iova=(u64)r[0x708/4]<<8;
  u8* cs=iova_ptr(cfg_iova,0x28); u64 cfg=0; if(cs) memcpy(&cfg,cs+0x20,8);
  u32 fmt=(u32)(cfg&0x7F), blk=(u32)((cfg>>11)&15), bh=(u32)((cfg>>15)&15);
  u32 sw=(u32)((cfg>>32)&0x3FFF)+1, sh=(u32)((cfg>>46)&0x3FFF)+1;
  if(!cs){ fmt=0x44; sw=fw; sh=fh; }
  if(getenv("SWR_VIC_FMT")) fmt=(u32)strtoul(getenv("SWR_VIC_FMT"),0,0);
  u32 w=fw<sw? fw : sw, h=fh<sh? fh : sh;
  { static int said; if(said<3){ said++; LOG("video: VIC config %016llx: format %x, %s (block height %u), surface %ux%u, picture %ux%u\n",(unsigned long long)cfg,fmt,blk? "block linear" : "pitch linear",1u<<bh,sw,sh,fw,fh); } }
  if(fmt==0x1F || fmt==0x20){
    u32 pitch=sw*4; u64 lim= blk? (u64)pitch*(((sh+(8u<<bh)-1)/(8u<<bh))*(8u<<bh)) : (u64)pitch*sh;
    u8* py=iova_ptr(ly,lim); if(!py){ py=iova_ptr(ly,(u64)pitch*h); lim=(u64)pitch*h; }
    if(!py){ static int said; if(said<4){ said++; LOG("video: VIC output at iova %llx not mapped\n",(unsigned long long)ly); } return; }
    static u8* row; static u32 rcap; if(rcap<pitch){ row=realloc(row,pitch); rcap=pitch; }
    for(u32 y=0;y<h;y++){
      const u8* Y=fy+(u64)y*fw; const u8* UV=fuv+(u64)(y/2)*fw;
      vic_rgba_row(row,Y,UV,w,fmt==0x1F);
      if(!blk) vic_put(py,(u64)y*pitch,row,w*4,lim);
      else for(u32 xb=0;xb<w*4;xb+=16){ u32 n=w*4-xb<16? w*4-xb : 16; vic_put(py,bl_offset(xb,y,0,pitch,sh,bh,0),row+xb,n,lim); } }
    gpu_note_ext_write(py,lim);
    { static int said; if(said<2){ said++; LOG("video: VIC wrote a %ux%u RGBA picture at iova %llx\n",w,h,(unsigned long long)ly); } }
    return; }
  /* NV12. pitch linear rows are 256 aligned */
  u32 pitch= blk? sw : (sw+255)&~255u;
  u64 ylim=(u64)pitch*sh, clim=(u64)pitch*((sh+1)/2);
  if(blk){ u32 gy=8u<<bh; ylim=(u64)pitch*((sh+gy-1)/gy*gy); clim=(u64)pitch*(((sh+1)/2+gy-1)/gy*gy); }
  u8* py=iova_ptr(ly,ylim); u8* pc= lc? iova_ptr(lc,clim) : NULL;
  if(!py){ static int said; if(said<4){ said++; LOG("video: VIC output luma at iova %llx not mapped\n",(unsigned long long)ly); } return; }
  for(u32 y=0;y<h;y++){ const u8* s=fy+(u64)y*fw;
    if(!blk) vic_put(py,(u64)y*pitch,s,w,ylim);
    else for(u32 x=0;x<w;x+=16){ u32 n=w-x<16? w-x : 16; vic_put(py,bl_offset(x,y,0,pitch,sh,bh,0),s+x,n,ylim); } }
  if(pc) for(u32 y=0;y<h/2;y++){ const u8* s=fuv+(u64)y*fw;
    if(!blk) vic_put(pc,(u64)y*pitch,s,w,clim);
    else for(u32 x=0;x<w;x+=16){ u32 n=w-x<16? w-x : 16; vic_put(pc,bl_offset(x,y,0,pitch,(sh+1)/2,bh,0),s+x,n,clim); } }
  gpu_note_ext_write(py,ylim); if(pc) gpu_note_ext_write(pc,clim);
  { static int said; if(said<2){ said++; LOG("video: VIC wrote a %ux%u NV12 picture (luma iova %llx, chroma %llx, pitch %u)\n",w,h,(unsigned long long)ly,(unsigned long long)lc,pitch); } } }

/* ------------------------------------------------------------ host1x command stream */
typedef struct { int is_vic; u32 syncpt; u32 regs[0x1000/4]; u32 method; } H1Ch;

static void dev_method(H1Ch* ch, u32 m, u32 v){
  u32 off=m<<2; if(off<0x1000) ch->regs[off/4]=v;
  if(off==0x300){ if(ch->is_vic) vic_execute(ch->regs); else nvdec_execute(ch->regs); } }

static void reg_write(H1Ch* ch, u32 cls, u32 off, u32 v){
  if(cls==0x1) return;                       /* host1x class itself, incrs are already counted from the submit */
  if(off==0x10) ch->method=v; else if(off==0x11) dev_method(ch,ch->method,v); }

static void run_words(H1Ch* ch, const u32* w, u32 n){
  u32 cls=ch->is_vic? 0x5D : 0xF0;
  for(u32 i=0;i<n;){
    u32 x=w[i++], op=x>>28;
    switch(op){
      case 0: { cls=(x>>6)&0x3FF; u32 off=(x>>16)&0xFFF, mask=x&0x3F; for(int b=0;b<6;b++) if(mask&(1u<<b)){ if(i>=n) return; reg_write(ch,cls,off+b,w[i++]); } break; }
      case 1: { u32 off=(x>>16)&0xFFF, c=x&0xFFFF; for(u32 k=0;k<c && i<n;k++) reg_write(ch,cls,off+k,w[i++]); break; }
      case 2: { u32 off=(x>>16)&0xFFF, c=x&0xFFFF; for(u32 k=0;k<c && i<n;k++) reg_write(ch,cls,off,w[i++]); break; }
      case 3: { u32 off=(x>>16)&0xFFF, mask=x&0xFFFF; for(int b=0;b<16;b++) if(mask&(1u<<b)){ if(i>=n) return; reg_write(ch,cls,off+b,w[i++]); } break; }
      case 4: reg_write(ch,cls,(x>>16)&0xFFF,x&0xFFFF); break;
      default: { static int said; if(said<6){ said++; LOG("video: host1x opcode %u not handled (word %08x)\n",op,x); } return; }
    } } }

/* ------------------------------------------------------------ channel ioctls */
/* the channel syncpoints come from the same allocator as the GPU ones, so they're low numbers like yuzu gives out.
   NVIDIA's video library (NvMMLite) indexes a per syncpoint table with the id GET_SYNCPOINT returns: an id past 191
   left the entry at 0x7fbfffff (kirby star allies crashed in NvRmStreamFlush), and a high one like 185 walks off the
   end of the table (smo crashed in NvRmStreamBegin on its first VIC job) */
static H1Ch g_ch[2];

u32 host1x_ioctl(int is_vic, u32 cmd, u8* d, u32 n){
  h_init(); pm_lock(&g_hlk);
  H1Ch* ch=&g_ch[is_vic? 1 : 0]; ch->is_vic=is_vic; if(!ch->syncpt) ch->syncpt=syncpt_alloc();
  u32 r=0, grp=(cmd>>8)&0xFF, nr=cmd&0xFF;
  if(grp==0x48){ /* SET_NVMAP_FD etc */ }
  else if(grp==0) switch(nr){
    case 0x01: { /* SUBMIT: counts, cmdbufs {memid, offset, words}, relocs, reloc shifts, syncpt incrs {id, n, ?x3}, fences {id, value} */
      u32 ncb=rd32(d,0), nrel=rd32(d,4), nsp=rd32(d,8), nfe=rd32(d,12); u64 o=16;   /* 64-bit: guest counts must not wrap past the size check */
      u32 cbo=(u32)o; o+=(u64)ncb*12+(u64)nrel*20; u32 spo=(u32)o; o+=(u64)nsp*20; u32 feo=(u32)o;
      if(o>n){ r=1; break; }
      for(u32 i=0;i<ncb;i++){ u32 mem=rd32(d,cbo+i*12), off=rd32(d,cbo+i*12+4), wc=rd32(d,cbo+i*12+8);
        u64 a=nvmap_addr(mem); if(!a) a=nvmap_addr_by_id(mem); if(!a || !wc || wc>0x100000) continue;
        run_words(ch,(const u32*)GP(a+off),wc); }
      for(u32 i=0;i<nsp;i++){ u32 id=rd32(d,spo+i*20), inc=rd32(d,spo+i*20+4); if(!id) id=ch->syncpt;
        for(u32 k=0;k<inc && k<64;k++) syncpt_incr(id);
        if(i<nfe && feo+i*4+4<=n){ u32 v=syncpt_read(id); memcpy(d+feo+i*4,&v,4); } }   /* fence thresholds, u32 each */
      { static int said; if(said<3){ said++; LOG("video: %s submit: %u command buffers, %u relocs, %u syncpoint increments, %u fences (%u bytes)\n",is_vic? "vic" : "nvdec",ncb,nrel,nsp,nfe,n); } }
      break; }
    case 0x02: { u32 v=ch->syncpt; memcpy(d+4,&v,4); break; }          /* GET_SYNCPOINT */
    case 0x03: { u32 v=0; memcpy(d+4,&v,4); break; }                    /* GET_WAITBASE */
    case 0x07: break;                                                   /* SET_SUBMIT_TIMEOUT */
    case 0x09: { u32 ne=rd32(d,0); for(u32 i=0;i<ne && 12+i*8+8<=n;i++){ u32 h=rd32(d,12+i*8); u32 io=iova_map(h); memcpy(d+12+i*8+4,&io,4); } break; }   /* MAP_BUFFER */
    case 0x0A: break;                                                   /* UNMAP_BUFFER: we leave the iova mapped */
    default: { static int said; if(said<8){ said++; LOG("video: %s ioctl %08x not handled\n",is_vic? "vic" : "nvdec",cmd); } break; }
  }
  else { static int said; if(said<8){ said++; LOG("video: %s ioctl %08x not handled\n",is_vic? "vic" : "nvdec",cmd); } }
  pm_unlock(&g_hlk); return r; }
