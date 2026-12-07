//
// Academic License - for use in teaching, academic research, and meeting
// course requirements at degree granting institutions only.  Not for
// government, commercial, or other organizational use.
//
// File: unit_can_sender.h
//
// Code generated for Simulink model 'unit_can_sender'.
//
// Model version                  : 1.9
// Simulink Coder version         : 26.2 (R2026b) 22-May-2026
// C/C++ source code generated on : Mon Dec  7 19:23:46 2026
//
// Target selection: ert.tlc
// Embedded hardware selection: ARM Compatible->ARM Cortex-A (64-bit)
// Code generation objectives: Unspecified
// Validation result: Not run
//
#ifndef UNIT_CAN_SENDER_H_
#define UNIT_CAN_SENDER_H_
#include "rtwtypes.h"
#include "unit_can_sender_types.h"
#include <cstring>

// Block signals and states (default storage) for system '<Root>'
struct DW_unit_can_sender_T {
  real_T start_t;                      // '<Root>/Fcn'
  uint8_T alive;                       // '<Root>/Fcn'
  boolean_T alive_not_empty;           // '<Root>/Fcn'
};

// External inputs (root inport signals with default storage)
struct ExtU_unit_can_sender_T {
  real_T limit;                        // '<Root>/limit'
  real_T detected;                     // '<Root>/detected'
  real_T ready;                        // '<Root>/ready'
  real_T last_t;                       // '<Root>/last_t'
  real_T now;                          // '<Root>/now'
};

// External outputs (root outports fed by signals with default storage)
struct ExtY_unit_can_sender_T {
  real_T send;                         // '<Root>/send'
  uint8_T data[4];                     // '<Root>/data'
};

// Parameters (default storage)
struct P_unit_can_sender_T_ {
  real_T BOOT_SEC;                     // Variable: BOOT_SEC
                                          //  Referenced by: '<Root>/Fcn'

  real_T STALL_SEC;                    // Variable: STALL_SEC
                                          //  Referenced by: '<Root>/Fcn'

};

// Block parameters (default storage)
#ifdef __cplusplus

extern "C"
{

#endif

  extern P_unit_can_sender_T unit_can_sender_P;

#ifdef __cplusplus

}

#endif

// Block signals and states (default storage)
#ifdef __cplusplus

extern "C"
{

#endif

  extern struct DW_unit_can_sender_T unit_can_sender_DW;

#ifdef __cplusplus

}

#endif

#ifdef __cplusplus

extern "C"
{

#endif

  // External inputs (root inport signals with default storage)
  extern struct ExtU_unit_can_sender_T unit_can_sender_U;

  // External outputs (root outports fed by signals with default storage)
  extern struct ExtY_unit_can_sender_T unit_can_sender_Y;

#ifdef __cplusplus

}

#endif

#ifdef __cplusplus

extern "C"
{

#endif

  // Model entry point functions
  extern void unit_can_sender_initialize(void);
  extern void unit_can_sender_step(void);
  extern void unit_can_sender_terminate(void);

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
//  '<Root>' : 'unit_can_sender'
//  '<S1>'   : 'unit_can_sender/Fcn'


//-
//  Requirements for '<Root>': unit_can_sender

//
//  Inherited requirements for '<Root>/Fcn':
//   1. SWR-04 CAN 송신
//   2. SWR-11 CAN 메시지
//   3. SWR-31 생존 확인
//   4. SWR-32 인식 정지
//   5. SWR-33 고장 시 동작
//   6. SWR-34 시작 상태


#endif                                 // UNIT_CAN_SENDER_H_

//
// File trailer for generated code.
//
// [EOF]
//
