//
// Input signature:
// Name                 Index   Mask Register SysValue  Format   Used
// -------------------- ----- ------ -------- -------- ------- ------
// TEXCOORD                10   xyzw        0     NONE   float       
// TEXCOORD                11   xyzw        1     NONE   float   xyz 
// TEXCOORD                 0   xyzw        2     NONE   float   xy  
// SV_Position              0   xyzw        3      POS   float   xyzw
//
ps_5_0
dcl_globalFlags refactoringAllowed
dcl_constantbuffer CB0[184], immediateIndexed
dcl_constantbuffer CB3[3], immediateIndexed
dcl_input_ps linear centroid v1.xyz
dcl_input_ps linear v2.xy
dcl_input_ps_siv linear noperspective v3.xyzw, position
dcl_output o0.xyzw
dcl_output o1.xyzw
dcl_output o2.xyzw
dcl_output o3.xyzw
dcl_output o4.xyzw
dcl_output o5.xyzw
dcl_temps 3
lt r0.x, l(0.500000), cb3[2].x
movc r0.w, r0.x, l(8), l(1)
if_nz r0.x
  mov_sat o5.xyz, cb3[1].xyzx
  mov_sat o5.w, cb3[2].y
else
  mov o5.xyzw, l(0,0,0,0)
endif
iadd r0.w, r0.w, l(32)
utof r0.w, r0.w
mul o2.w, r0.w, l(0.003921569)
mov o2.xyz, l(0.000000, 0.500000, 0.400000, 0.000000)
mov_sat o3.xyz, cb3[0].xyzx
mov o3.w, l(1.000000)
mad o1.xyz, v1.xyzx, l(0.500000, 0.500000, 0.500000, 0.000000), l(0.500000, 0.500000, 0.500000, 0.000000)
mov o1.w, l(1.000000)
mov o0.xyzw, l(0,0,0,0)
mov o4.xyzw, l(0,0,0,0)
ret