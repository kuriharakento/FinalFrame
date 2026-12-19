#pragma once

namespace FinalFrame::SensorName
{
// 自作コントローラーから届く値の名前（KCE::SensorInput で読む）。
// Arduino のスケッチ（arduino/SensorSender）は、ピン名をそのまま名前にして送る。
// 拡張ボードのコネクタ 1 つにつき、メイン（黄）とサブ（白）の 2 ピンがある。

// ---- デジタル（0 / 1）----
inline constexpr const char* kD0 = "D0"; // コネクタ D0/D1 のメイン（UART の RX と共用）
inline constexpr const char* kD1 = "D1"; // コネクタ D0/D1 のサブ（UART の TX と共用）
inline constexpr const char* kD2 = "D2"; // コネクタ D2/D3 のメイン
inline constexpr const char* kD3 = "D3"; // コネクタ D2/D3 のサブ（PWM 可）
inline constexpr const char* kD4 = "D4"; // コネクタ D4/D5 のメイン
inline constexpr const char* kD5 = "D5"; // コネクタ D4/D5 のサブ（PWM 可）
inline constexpr const char* kD6 = "D6"; // コネクタ D6/D7 のメイン（PWM 可）
inline constexpr const char* kD7 = "D7"; // コネクタ D6/D7 のサブ

// ---- アナログ（0〜1023）。デジタルとしても使える ----
inline constexpr const char* kA0 = "A0"; // コネクタ A0/A1 のメイン
inline constexpr const char* kA1 = "A1"; // コネクタ A0/A1 のサブ
inline constexpr const char* kA2 = "A2"; // コネクタ A2/A3 のメイン
inline constexpr const char* kA3 = "A3"; // コネクタ A2/A3 のサブ
inline constexpr const char* kA6 = "A6"; // コネクタ A6/A7 のメイン
inline constexpr const char* kA7 = "A7"; // コネクタ A6/A7 のサブ

// I2C のコネクタ（SDA = A4 / SCL = A5）は、I2C を使わなければアナログとして読める。
// I2C のセンサーをつなぐときは、スケッチ側で読んだ値に名前を付けて送る（例: "ACCEL_X"）
inline constexpr const char* kA4 = "A4"; // I2C のコネクタの SDA
inline constexpr const char* kA5 = "A5"; // I2C のコネクタの SCL

// ---- ゲームでの役割。配線を変えたらここだけ直す ----
inline constexpr const char* kPrimary = kA5;   // メイン操作（GameAction::Primary）のセンサー
inline constexpr const char* kSecondary = kA2; // サブ操作（GameAction::Secondary）のセンサー
} // namespace FinalFrame::SensorName
