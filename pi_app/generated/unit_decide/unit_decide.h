//
// Academic License - for use in teaching, academic research, and meeting
// course requirements at degree granting institutions only.  Not for
// government, commercial, or other organizational use.
//
// File: unit_decide.h
//
// Code generated for Simulink model 'unit_decide'.
//
// Model version                  : 1.26
// Simulink Coder version         : 26.2 (R2026b) 22-May-2026
// C/C++ source code generated on : Mon Dec  7 19:20:34 2026
//
// Target selection: ert.tlc
// Embedded hardware selection: ARM Compatible->ARM Cortex-A (64-bit)
// Code generation objectives: Unspecified
// Validation result: Not run
//
#ifndef UNIT_DECIDE_H_
#define UNIT_DECIDE_H_
#include "rtwtypes.h"
#include "unit_decide_types.h"
#include <cstring>

// Block signals and states (default storage) for system '<Root>'
struct DW_unit_decide_T {
  real_T qc[5];                        // '<Root>/Fcn'
  real_T len;                          // '<Root>/Fcn'
  real_T prev_t;                       // '<Root>/Fcn'
  real_T limit;                        // '<Root>/Fcn'
};

// External inputs (root inport signals with default storage)
struct ExtU_unit_decide_T {
  real_T cls;                          // '<Root>/cls'
  real_T now;                          // '<Root>/now'
};

// External outputs (root outports fed by signals with default storage)
struct ExtY_unit_decide_T {
  real_T speed_limit;                  // '<Root>/speed_limit'
  real_T detected;                     // '<Root>/detected'
};

// Parameters (default storage)
struct P_unit_decide_T_ {
  real_T STALL_SEC;                    // Variable: STALL_SEC
                                          //  Referenced by: '<Root>/Fcn'

  real_T VOTE_K;                       // Variable: VOTE_K
                                          //  Referenced by: '<Root>/Fcn'

};

// Block parameters (default storage)
#ifdef __cplusplus

extern "C"
{

#endif

  extern P_unit_decide_T unit_decide_P;

#ifdef __cplusplus

}

#endif

// Block signals and states (default storage)
#ifdef __cplusplus

extern "C"
{

#endif

  extern struct DW_unit_decide_T unit_decide_DW;

#ifdef __cplusplus

}

#endif

#ifdef __cplusplus

extern "C"
{

#endif

  // External inputs (root inport signals with default storage)
  extern struct ExtU_unit_decide_T unit_decide_U;

  // External outputs (root outports fed by signals with default storage)
  extern struct ExtY_unit_decide_T unit_decide_Y;

#ifdef __cplusplus

}

#endif

#ifdef __cplusplus

extern "C"
{

#endif

  // Model entry point functions
  extern void unit_decide_initialize(void);
  extern void unit_decide_step(void);
  extern void unit_decide_terminate(void);

#ifdef __cplusplus

}

#endif

//-
//  The generated code includes comments that allow you to trace directly
//  back to the appropriate location in the model.  The basic format
//  is <system>/block_name, where system is the system number (uniquely
//  assigned by Simulink) and block_name is the name of the block.
//
//  Use the MATLAB hilite_system command to trace the generated code back
//  to the model.  For example,
//
//  hilite_system('<S3>')    - opens system 3
//  hilite_system('<S3>/Kp') - opens and selects block Kp which resides in S3
//
//  Here is the system hierarchy for this model
//
//  '<Root>' : 'unit_decide'
//  '<S1>'   : 'unit_decide/Fcn'


//-
//  Requirements for '<Root>': unit_decide

//
//  Inherited requirements for '<Root>/Fcn':
//   1. SWR-02 확정
//   2. SWR-03 제한속도 유지
//   3. SWR-22 응답 시간


#endif                                 // UNIT_DECIDE_H_

//
// File trailer for generated code.
//
// [EOF]
//
