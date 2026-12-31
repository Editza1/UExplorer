//
// Input signature:
// Name                 Index   Mask Register SysValue  Format   Used
// -------------------- ----- ------ -------- -------- ------- ------
// ATTRIBUTE                0   xyzw        0     NONE   float   xyz 
// ATTRIBUTE               13   x           1     NONE    uint   x   
//
// Output signature:
// Name                 Index   Mask Register SysValue  Format   Used
// -------------------- ----- ------ -------- -------- ------- ------
// TEXCOORD                11   xyzw        1     NONE   float   xyz 
// SV_POSITION              0   xyzw        5      POS   float   xyzw
//
vs_5_0
dcl_globalFlags refactoringAllowed
dcl_constantbuffer CB0[150], immediateIndexed
dcl_constantbuffer CB2[2], immediateIndexed
dcl_resource_structured t0, 16
dcl_input v0.xyz
dcl_input v1.x
dcl_output o1.xyz
dcl_output_siv o5.xyzw, position
dcl_temps 4
imul [precise(x)] null, r0.x, v1.x, l(36)
ld_structured_indexable [precise(xyz)](structured_buffer, stride=16)(mixed,mixed,mixed,mixed) r1.xyz, r0.x, l(0), t0.xyzx
imad [precise(xy)] r0.xy, v1.xxxx, l(36, 36, 0, 0), l(1, 3, 0, 0)
ld_structured_indexable(structured_buffer, stride=16)(mixed,mixed,mixed,mixed) r2.xyz, r0.x, l(0), t0.xyzx
imad r0.z, v1.x, l(36), l(2)
ld_structured_indexable(structured_buffer, stride=16)(mixed,mixed,mixed,mixed) r3.xyz, r0.z, l(0), t0.xyzx
ld_structured_indexable(structured_buffer, stride=16)(mixed,mixed,mixed,mixed) r0.xzw, r0.y, l(0), t0.xxyz
mul r1.xyz, r1.xyzx, v0.xxxx
mad r1.xyz, r2.xyzx, v0.yyyy, r1.xyzx
mad r1.xyz, r3.xyzx, v0.zzzz, r1.xyzx
add r0.xzw, r0.xxzw, r1.xxyz
add r0.xzw, r0.xxzw, cb0[70].xxyz
lt r1.x, l(0.500000), cb2[1].x
if_nz r1.x
  sincos [precise(y)] r1.y, null, cb0[142].z
  mul [precise(z)] r1.z, r1.y, cb2[1].y
  mov [precise(xy)] r1.xy, l(0.000000, 0.000000, 0.000000, 0.000000)
else
  mov r1.xyz, l(0,0,0,0)
endif
add r0.xzw, r0.xxzw, r1.xxyz
mul r2.xyzw, r0.zzzz, cb0[1].xyzw
mad r2.xyzw, r0.xxxx, cb0[0].xyzw, r2.xyzw
mad r0.xyzw, r0.wwww, cb0[2].xyzw, r2.xyzw
add o5.xyzw, r0.xyzw, cb0[3].xyzw
mov o1.xyz, l(0,0,1,0)
ret