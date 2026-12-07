//
// Academic License - for use in teaching, academic research, and meeting
// course requirements at degree granting institutions only.  Not for
// government, commercial, or other organizational use.
//
// File: unit_decide.cpp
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
#include "unit_decide.h"
#include "rtwtypes.h"
#include <cmath>
#include <cstring>

// Named constants for MATLAB Function: '<Root>/Fcn'
const real_T unit_decide_VOTE_N{ 5.0 };

// Block signals and states (default storage)
DW_unit_decide_T unit_decide_DW;

// External inputs (root inport signals with default storage)
ExtU_unit_decide_T unit_decide_U;

// External outputs (root outports fed by signals with default storage)
ExtY_unit_decide_T unit_decide_Y;

// Model step function
void unit_decide_step(void)
{
  real_T cnt[4];
  real_T cls;
  int32_T i;

  // MATLAB Function: '<Root>/Fcn' incorporates:
  //   Inport: '<Root>/cls'
  //   Inport: '<Root>/now'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-02 확정
  //   2. SWR-03 제한속도 유지
  //   3. SWR-22 응답 시간

  cls = unit_decide_U.cls;

  // MATLAB Function 'Fcn': '<S1>:1'
  // '<S1>:1:3' TOL = 1e-9;
  //  시각 비교 오차 [초] (소수 합이 1.0보다 아주 조금 작게 나오는 것 보정)
  // '<S1>:1:6' if isempty(qc)
  //  입력 정리: 클래스값이 0~4 정수가 아니면 0(표지판 없음)으로 봄 (cnt 배열 인덱스 보호) 
  // '<S1>:1:14' if ~(cls >= 0 && cls <= 4 && cls == floor(cls))
  if ((unit_decide_U.cls < 0.0) || (unit_decide_U.cls > 4.0) ||
      (unit_decide_U.cls != std::floor(unit_decide_U.cls))) {
    // '<S1>:1:15' cls = 0;
    cls = 0.0;
  }

  //  인식 정지에서 벗어난 첫 프레임: 기록을 비우고 이 프레임부터 다시 셈 (SWR-02, SWR-32) 
  // '<S1>:1:19' if len > 0 && now - prev_t >= STALL_SEC - TOL
  if ((unit_decide_DW.len > 0.0) && ((unit_decide_U.now - unit_decide_DW.prev_t)
       >= (unit_decide_P.STALL_SEC - 1.0E-9))) {
    // '<S1>:1:20' len = 0;
    unit_decide_DW.len = 0.0;
  }

  // '<S1>:1:22' prev_t = now;
  unit_decide_DW.prev_t = unit_decide_U.now;

  //  큐에 추가 (가득 찼으면 가장 오래된 값을 버림)
  // '<S1>:1:25' if len == VOTE_N
  if (unit_decide_DW.len == unit_decide_VOTE_N) {
    // '<S1>:1:26' qc(1:VOTE_N - 1) = qc(2:VOTE_N);
    unit_decide_DW.qc[0] = unit_decide_DW.qc[1];
    unit_decide_DW.qc[1] = unit_decide_DW.qc[2];
    unit_decide_DW.qc[2] = unit_decide_DW.qc[3];
    unit_decide_DW.qc[3] = unit_decide_DW.qc[4];
  } else {
    // '<S1>:1:27' else
    // '<S1>:1:28' len = len + 1;
    unit_decide_DW.len++;
  }

  // '<S1>:1:30' qc(len) = cls;
  unit_decide_DW.qc[static_cast<int32_T>(unit_decide_DW.len) -
    static_cast<int32_T>(1)] = cls;

  // Outport: '<Root>/detected' incorporates:
  //   MATLAB Function: '<Root>/Fcn'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-02 확정
  //   2. SWR-03 제한속도 유지
  //   3. SWR-22 응답 시간

  //  확정 판단
  // '<S1>:1:33' detected = 0;
  unit_decide_Y.detected = 0.0;

  // MATLAB Function: '<Root>/Fcn'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-02 확정
  //   2. SWR-03 제한속도 유지
  //   3. SWR-22 응답 시간

  // '<S1>:1:34' if len == VOTE_N
  if (unit_decide_DW.len == unit_decide_VOTE_N) {
    // '<S1>:1:35' cnt = zeros(4, 1);
    cnt[0] = 0.0;
    cnt[1] = 0.0;
    cnt[2] = 0.0;
    cnt[3] = 0.0;

    // '<S1>:1:36' for i = 1:VOTE_N
    for (i = 0; i < static_cast<int8_T>(5); i += static_cast<int32_T>(1)) {
      // '<S1>:1:37' c = qc(i);
      // '<S1>:1:38' if c > 0
      cls = unit_decide_DW.qc[i];
      if (cls > 0.0) {
        // '<S1>:1:39' cnt(c) = cnt(c) + 1;
        cnt[static_cast<int32_T>(cls) - static_cast<int32_T>(1)]++;
      }
    }

    // '<S1>:1:42' for c = 1:4
    // '<S1>:1:43' if cnt(c) >= VOTE_K
    if (cnt[0] >= unit_decide_P.VOTE_K) {
      // Outport: '<Root>/detected'
      // '<S1>:1:44' detected = 1;
      unit_decide_Y.detected = 1.0;

      // '<S1>:1:45' limit = c;
      unit_decide_DW.limit = 1.0;

      //  확정되면 제한속도 갱신, 확정이 풀려도 이전 값 유지 (SWR-03)
    }

    // '<S1>:1:43' if cnt(c) >= VOTE_K
    if (cnt[1] >= unit_decide_P.VOTE_K) {
      // Outport: '<Root>/detected'
      // '<S1>:1:44' detected = 1;
      unit_decide_Y.detected = 1.0;

      // '<S1>:1:45' limit = c;
      unit_decide_DW.limit = 2.0;

      //  확정되면 제한속도 갱신, 확정이 풀려도 이전 값 유지 (SWR-03)
    }

    // '<S1>:1:43' if cnt(c) >= VOTE_K
    if (cnt[2] >= unit_decide_P.VOTE_K) {
      // Outport: '<Root>/detected'
      // '<S1>:1:44' detected = 1;
      unit_decide_Y.detected = 1.0;

      // '<S1>:1:45' limit = c;
      unit_decide_DW.limit = 3.0;

      //  확정되면 제한속도 갱신, 확정이 풀려도 이전 값 유지 (SWR-03)
    }

    // '<S1>:1:43' if cnt(c) >= VOTE_K
    if (cnt[3] >= unit_decide_P.VOTE_K) {
      // Outport: '<Root>/detected'
      // '<S1>:1:44' detected = 1;
      unit_decide_Y.detected = 1.0;

      // '<S1>:1:45' limit = c;
      unit_decide_DW.limit = 4.0;

      //  확정되면 제한속도 갱신, 확정이 풀려도 이전 값 유지 (SWR-03)
    }
  }

  // Outport: '<Root>/speed_limit' incorporates:
  //   MATLAB Function: '<Root>/Fcn'
  //
  //  Block requirements for '<Root>/Fcn':
  //   1. SWR-02 확정
  //   2. SWR-03 제한속도 유지
  //   3. SWR-22 응답 시간

  // '<S1>:1:50' speed_limit = limit;
  unit_decide_Y.speed_limit = unit_decide_DW.limit;
}

// Model initialize function
void unit_decide_initialize(void)
{
  // Registration code

  // states (dwork)
  (void) std::memset(static_cast<void *>(&unit_decide_DW), 0,
                     sizeof(DW_unit_decide_T));

  // external inputs
  (void)std::memset(&unit_decide_U, 0, static_cast<size_t>(static_cast<uint32_T>
    (sizeof(ExtU_unit_decide_T))));

  // external outputs
  (void)std::memset(&unit_decide_Y, 0, static_cast<size_t>(static_cast<uint32_T>
    (sizeof(ExtY_unit_decide_T))));

  {
    int32_T i;

    // SystemInitialize for MATLAB Function: '<Root>/Fcn'
    //
    //  Block requirements for '<Root>/Fcn':
    //   1. SWR-02 확정
    //   2. SWR-03 제한속도 유지
    //   3. SWR-22 응답 시간

    // '<S1>:1:7' qc = zeros(VOTE_N, 1);
    for (i = 0; i < static_cast<int8_T>(5); i += static_cast<int32_T>(1)) {
      unit_decide_DW.qc[i] = 0.0;
    }

    //  최근 VOTE_N개 프레임의 클래스값
    // '<S1>:1:8' len = 0;
    unit_decide_DW.len = 0.0;

    //  큐에 든 값의 수
    // '<S1>:1:9' prev_t = 0;
    unit_decide_DW.prev_t = 0.0;

    //  직전 프레임 시각
    // '<S1>:1:10' limit = 0;
    unit_decide_DW.limit = 0.0;

    // End of SystemInitialize for MATLAB Function: '<Root>/Fcn'
    //  현재 제한속도 클래스
  }
}

// Model terminate function
void unit_decide_terminate(void)
{
  // (no terminate code required)
}

//
// File trailer for generated code.
//
// [EOF]
//
