//
// Input signature:
// Name                 Index   Mask Register SysValue  Format   Used
// -------------------- ----- ------ -------- -------- ------- ------
// TEXCOORD                 0   xyzw        0     NONE   float   xy  
//
ps_5_0
dcl_globalFlags refactoringAllowed
dcl_constantbuffer CB0[184], immediateIndexed
dcl_constantbuffer CB1[1], immediateIndexed
dcl_input_ps linear v0.xy
dcl_output o0.xyzw
dcl_temps 2
add r0.x, v0.x, l(1.000000)
rcp r0.x, r0.x
round_pi_sat r0.y, v0.y
mul r1.xyz, cb1[0].xyzx, r0.xxxx
mul r0.w, r0.y, cb1[0].w
mul o0.xyz, r1.xyzx, r0.wwww
mov o0.w, r0.w
ret