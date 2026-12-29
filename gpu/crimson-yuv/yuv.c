// NEON version of Crimson's 4:2:0 -> RGBA8 loop (NativeBridgeMetalFrontend.mm, bergamotaYCbCrFill/Texture); same integer math, same bytes out.
#include <arm_neon.h>
#include <stddef.h>
#include <stdint.h>
#define S static inline __attribute__((always_inline))
S int clip(int v){return v<0?0:v>255?255:v;}
S int16x8_t sc(int16x8_t v){return vshrq_n_s16(vaddq_s16(vmulq_n_s16(v,73),vandq_s16(vshrq_n_s16(vmulq_n_s16(v,73),15),vdupq_n_s16(63))),6);} // v*292/256, toward zero
S uint8x8_t mix(int32x4_t l,int32x4_t h,int16x8_t a,int ka,int16x8_t b,int kb){
 l=vmlal_n_s16(vmlal_n_s16(l,vget_low_s16(a),ka),vget_low_s16(b),kb);h=vmlal_n_s16(vmlal_n_s16(h,vget_high_s16(a),ka),vget_high_s16(b),kb);
 return vqmovun_s16(vcombine_s16(vshrn_n_s32(l,8),vshrn_n_s32(h,8)));}
S uint8x8x4_t px8(uint8x8_t y,int16x8_t cb,int16x8_t cv,int video){
 int16x8_t yy=vreinterpretq_s16_u16(vmovl_u8(y));int k=256;if(video){yy=vsubq_s16(yy,vdupq_n_s16(16));k=298;}
 int32x4_t r=vdupq_n_s32(128),l=vmlal_n_s16(r,vget_low_s16(yy),k),h=vmlal_n_s16(r,vget_high_s16(yy),k);
 uint8x8x4_t o={{mix(l,h,cv,359,cb,0),mix(l,h,cb,-88,cv,-183),mix(l,h,cb,454,cv,0),vdup_n_u8(255)}};return o;}
__attribute__((section("__TEXT,__text"))) void yuv(const uint8_t *y,const uint8_t *c,uint8_t *o,size_t w,size_t h,size_t yrow,size_t crow,uint32_t pf){
 const int video=pf=='420v'||pf=='x420';
 for(size_t j=0;j<h;j++,y+=yrow){const uint8_t *cr=c+crow*(j/2);size_t i=0;
  for(;i+16<=w;i+=16,o+=64){
   uint8x16_t yv=vld1q_u8(y+i);uint8x8x2_t uv=vld2_u8(cr+i);
   int16x8_t cb=vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(uv.val[0])),vdupq_n_s16(128)),cv=vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(uv.val[1])),vdupq_n_s16(128));
   if(video){cb=sc(cb);cv=sc(cv);}
   vst4_u8(o,px8(vget_low_u8(yv),vzip1q_s16(cb,cb),vzip1q_s16(cv,cv),video));
   vst4_u8(o+32,px8(vget_high_u8(yv),vzip2q_s16(cb,cb),vzip2q_s16(cv,cv),video));}
#pragma clang loop vectorize(disable) unroll(disable) interleave(disable)
  for(;i<w;i++,o+=4){int yy=y[i],cb=cr[i&~(size_t)1]-128,cv=cr[i|1]-128;
   if(video){yy=(yy-16)*298;cb=cb*292/256;cv=cv*292/256;}else yy<<=8;
   o[0]=clip((yy+359*cv+128)>>8);o[1]=clip((yy-88*cb-183*cv+128)>>8);o[2]=clip((yy+454*cb+128)>>8);o[3]=255;}}
}
