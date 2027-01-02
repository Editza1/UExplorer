//
// Input signature:
// Name                 Index   Mask Register SysValue  Format   Used
// -------------------- ----- ------ -------- -------- ------- ------
// TEXCOORD                11   xyzw        1     NONE   float   xyz 
// TEXCOORD                 0   xyzw        2     NONE   float   xy  
// SV_Position              0   xyzw        3      POS   float   xyzw
//
ps_5_0
dcl_globalFlags refactoringAllowed
dcl_constantbuffer CB0[184], immediateIndexed
dcl_constantbuffer CB1[1], immediateIndexed
dcl_input_ps linear centroid v1.xyz
dcl_input_ps linear v2.xy
dcl_output o0.xyzw
dcl_output o1.xyzw
dcl_output o2.xyzw
dcl_output o3.xyzw
dcl_output o4.xyzw
dcl_output o5.xyzw
dcl_temps 2
add r0.x, v2.x, v2.y
mul r0.x, r0.x, l(0.500000)
lt r0.w, r0.x, l(0.500000)
discard_nz r0.w
mov o0.xyzw, l(0,0,0,0)
mad o1.xyz, v1.xyzx, l(0.500000, 0.500000, 0.500000, 0.000000), l(0.500000, 0.500000, 0.500000, 0.000000)
mov o1.w, l(1.000000)
mov o2.xyzw, l(0.000000, 0.500000, 0.500000, 0.129412)
mov_sat o3.xyz, cb1[0].xyzx
mov o3.w, l(1.000000)
mov o4.xyzw, l(0,0,0,0)
mov o5.xyzw, l(0,0,0,0)
ret