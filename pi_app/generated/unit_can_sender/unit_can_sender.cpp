//
// Academic License - for use in teaching, academic research, and meeting
// course requirements at degree granting institutions only.  Not for
// government, commercial, or other organizational use.
//
// File: unit_can_sender.cpp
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
#include "unit_can_sender.h"
#include <cmath>
#include "rtwtypes.h"
#include <cstring>

// Block signals and states (default storage)
DW_unit_can_sender_T unit_can_sender_DW;

// External inputs (root inport signals with default storage)
ExtU_unit_can_sender_T unit_can_sender_U;

// External outputs (root outports fed by signals with default storage)
ExtY_unit_can_sender_T unit_can_sender_Y;

// Model step function
void unit_can_sender_step(void)
{
  real_T tmp;
  int32_T send;

  // MATLAB Function: '<Root>/Fcn' incorporates:
  //   Inport: '<Root>/last_t'
  //   Inport: '<Root>/now'
  //   Inport: '<Root>/ready'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-04 CAN 송신
  //   2. SWR-11 CAN 메시지
  //   3. SWR-31 생존 확인
  //   4. SWR-32 인식 정지
  //   5. SWR-33 고장 시 동작
  //   6. SWR-34 시작 상태

  // MATLAB Function 'Fcn': '<S1>:1'
  // '<S1>:1:3' TOL = 1e-9;
  //  시각 비교 오차 [초] (소수 합의 반올림 오차 보정)
  // '<S1>:1:4' KMH = uint8([0 30 60 90 120]);
  //  클래스값 0~4 -> km/h (SWR-11 byte0)
  // '<S1>:1:7' if isempty(alive)
  if (!unit_can_sender_DW.alive_not_empty) {
    // '<S1>:1:8' alive = uint8(0);
    unit_can_sender_DW.alive_not_empty = true;

    //  다음 메시지의 alive counter
    // '<S1>:1:9' start_t = now;
    unit_can_sender_DW.start_t = unit_can_sender_U.now;

    //  프로그램 시작 시각 (SWR-34의 BOOT_SEC 기준)
  }

  //  송신 여부
  // '<S1>:1:13' if ready == 1
  if (unit_can_sender_U.ready == 1.0) {
    // '<S1>:1:14' send = double(now - last_t < STALL_SEC - TOL);
    send = ((unit_can_sender_U.now - unit_can_sender_U.last_t) <
            (unit_can_sender_P.STALL_SEC - 1.0E-9)) ? (static_cast<int32_T>(1)) :
      (static_cast<int32_T>(0));
  } else {
    // '<S1>:1:15' else
    // '<S1>:1:16' send = double(now - start_t < BOOT_SEC - TOL);
    send = ((unit_can_sender_U.now - unit_can_sender_DW.start_t) <
            (unit_can_sender_P.BOOT_SEC - 1.0E-9)) ? (static_cast<int32_T>(1)) :
      (static_cast<int32_T>(0));
  }

  // Outport: '<Root>/data' incorporates:
  //   MATLAB Function: '<Root>/Fcn'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-04 CAN 송신
  //   2. SWR-11 CAN 메시지
  //   3. SWR-31 생존 확인
  //   4. SWR-32 인식 정지
  //   5. SWR-33 고장 시 동작
  //   6. SWR-34 시작 상태

  //  메시지 (송신하지 않는 주기에도 만들어 둠)
  // '<S1>:1:20' data = zeros(4, 1, 'uint8');
  unit_can_sender_Y.data[0] = static_cast<uint8_T>(0U);
  unit_can_sender_Y.data[1] = static_cast<uint8_T>(0U);
  unit_can_sender_Y.data[3] = static_cast<uint8_T>(0U);

  // MATLAB Function: '<Root>/Fcn' incorporates:
  //   Inport: '<Root>/detected'
  //   Inport: '<Root>/limit'
  //   Inport: '<Root>/ready'
  //   Outport: '<Root>/data'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-04 CAN 송신
  //   2. SWR-11 CAN 메시지
  //   3. SWR-31 생존 확인
  //   4. SWR-32 인식 정지
  //   5. SWR-33 고장 시 동작
  //   6. SWR-34 시작 상태

  // '<S1>:1:21' if limit >= 0 && limit <= 4 && limit == floor(limit)
  if ((unit_can_sender_U.limit >= 0.0) && (unit_can_sender_U.limit <= 4.0) &&
      (unit_can_sender_U.limit == std::floor(unit_can_sender_U.limit))) {
    // '<S1>:1:22' data(1) = KMH(limit + 1);
    unit_can_sender_Y.data[0] = static_cast<uint8_T>(static_cast<int32_T>(
      static_cast<int32_T>(30) * (static_cast<int32_T>(static_cast<real_T>
      (unit_can_sender_U.limit + 1.0)) - static_cast<int32_T>(1))));
  }

  // '<S1>:1:24' if detected == 0 || detected == 1
  if ((unit_can_sender_U.detected == 0.0) || (unit_can_sender_U.detected == 1.0))
  {
    // '<S1>:1:25' data(2) = uint8(detected);
    tmp = std::round(unit_can_sender_U.detected);
    if (tmp < 256.0) {
      if (tmp >= 0.0) {
        unit_can_sender_Y.data[1] = static_cast<uint8_T>(tmp);
      } else {
        unit_can_sender_Y.data[1] = static_cast<uint8_T>(0U);
      }
    } else {
      unit_can_sender_Y.data[1] = MAX_uint8_T;
    }
  }

  // '<S1>:1:27' data(3) = alive;
  unit_can_sender_Y.data[2] = unit_can_sender_DW.alive;

  // '<S1>:1:28' if ready == 0 || ready == 1
  if ((unit_can_sender_U.ready == 0.0) || (unit_can_sender_U.ready == 1.0)) {
    // '<S1>:1:29' data(4) = uint8(ready);
    tmp = std::round(unit_can_sender_U.ready);
    if (tmp < 256.0) {
      if (tmp >= 0.0) {
        unit_can_sender_Y.data[3] = static_cast<uint8_T>(tmp);
      } else {
        unit_can_sender_Y.data[3] = static_cast<uint8_T>(0U);
      }
    } else {
      unit_can_sender_Y.data[3] = MAX_uint8_T;
    }
  }

  //  alive counter 증가 (uint8 포화를 피하려고 255 다음 0을 직접 처리)
  // '<S1>:1:33' if send == 1
  if (send == static_cast<int8_T>(1)) {
    // '<S1>:1:34' if alive == uint8(255)
    if (unit_can_sender_DW.alive == static_cast<uint8_T>(255)) {
      // '<S1>:1:35' alive = uint8(0);
      unit_can_sender_DW.alive = static_cast<uint8_T>(0U);
    } else {
      // '<S1>:1:36' else
      // '<S1>:1:37' alive = alive + uint8(1);
      unit_can_sender_DW.alive = static_cast<uint8_T>(static_cast<int32_T>(
        static_cast<int32_T>(unit_can_sender_DW.alive) + static_cast<int32_T>(1)));
    }
  }

  // Outport: '<Root>/send' incorporates:
  //   MATLAB Function: '<Root>/Fcn'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-04 CAN 송신
  //   2. SWR-11 CAN 메시지
  //   3. SWR-31 생존 확인
  //   4. SWR-32 인식 정지
  //   5. SWR-33 고장 시 동작
  //   6. SWR-34 시작 상태

  unit_can_sender_Y.send = static_cast<real_T>(send);
}

// Model initialize function
void unit_can_sender_initialize(void)
{
  // Registration code

  // states (dwork)
  (void) std::memset(static_cast<void *>(&unit_can_sender_DW), 0,
                     sizeof(DW_unit_can_sender_T));

  // external inputs
  (void)std::memset(&unit_can_sender_U, 0, static_cast<size_t>
                    (static_cast<uint32_T>(sizeof(ExtU_unit_can_sender_T))));

  // external outputs
  (void)std::memset(&unit_can_sender_Y, 0, static_cast<size_t>
                    (static_cast<uint32_T>(sizeof(ExtY_unit_can_sender_T))));

  // SystemInitialize for MATLAB Function: '<Root>/Fcn'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-04 CAN 송신
  //   2. SWR-11 CAN 메시지
  //   3. SWR-31 생존 확인
  //   4. SWR-32 인식 정지
  //   5. SWR-33 고장 시 동작
  //   6. SWR-34 시작 상태

  unit_can_sender_DW.alive_not_empty = false;
  unit_can_sender_DW.alive = static_cast<uint8_T>(0U);
}

// Model terminate function
void unit_can_sender_terminate(void)
{
  // (no terminate code required)
}

//
// File trailer for generated code.
//
// [EOF]
//
