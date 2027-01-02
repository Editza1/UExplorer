//
// Input signature:
// Name                 Index   Mask Register SysValue  Format   Used
// -------------------- ----- ------ -------- -------- ------- ------
// TEXCOORD                11   xyzw        1     NONE   float   xyz 
// TEXCOORD                 0   xyzw        2     NONE   float   xy  
//
ps_5_0
dcl_globalFlags refactoringAllowed
dcl_constantbuffer CB0[184], immediateIndexed
dcl_constantbuffer CB1[2], immediateIndexed
dcl_input_ps linear centroid v1.xyz
dcl_input_ps linear v2.xy
dcl_output o0.xyzw
dcl_output o1.xyzw
dcl_output o2.xyzw
dcl_output o3.xyzw
dcl_output o4.xyzw
dcl_output o5.xyzw
mov o0.xyzw, l(0,0,0,0)
mad o1.xyz, v1.xyzx, l(0.500000, 0.500000, 0.500000, 0.000000), l(0.500000, 0.500000, 0.500000, 0.000000)
mov o1.w, l(1.000000)
mov_sat o2.x, cb1[1].x
mov o2.y, l(0.500000)
mov_sat o2.z, cb1[1].y
mov o2.w, l(0.129412)
mul_sat o3.xyz, cb1[0].xyzx, v2.xxyx
mov o3.w, l(1.000000)
mov o4.xyzw, l(0,0,0,0)
mov o5.xyzw, l(0,0,0,0)
ret