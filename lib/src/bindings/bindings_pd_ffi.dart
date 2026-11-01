import 'dart:ffi' as ffi;
import 'package:ffi/ffi.dart';
import 'package:flutter_soloud/src/bindings/fork_native.dart' as fork;

/// Low-level FFI bindings for pd_bridge.cpp exports.
class PdBridgeFfi {
  /// Creates the bindings. The native symbols are resolved by the VM via
  /// `@Native` declarations in `fork_native.dart` (code asset
  /// `package:flutter_soloud/src/bindings.cpp`), so no library lookup is
  /// needed.
  const PdBridgeFfi();

  /// Initialize libpd audio and DSP. Identical re-init is a no-op;
  /// different parameters return -1. Returns 0 on success.
  int init(int sampleRate, int channels) =>
      fork.pdBridgeInit(sampleRate, channels);

  /// Open a PD patch tracked by [patchId].
  /// Returns 0 on success, 1 if already open, -1 on failure.
  int openPatch(String patchId, String dir, String filename) {
    final cId = patchId.toNativeUtf8();
    final cDir = dir.toNativeUtf8();
    final cFile = filename.toNativeUtf8();
    final result = fork.pdOpenPatch(cId, cDir, cFile);
    calloc.free(cId);
    calloc.free(cDir);
    calloc.free(cFile);
    return result;
  }

  /// Open a PD patch and route its `$0-dac` output to [channels] channels
  /// starting at zero-based [firstChannel], atomically with the open.
  /// Returns 0 on success, 1 if already open, -1 on failure, -2 if the patch
  /// has no `$0-dac` receiver.
  int openPatchRouted(String patchId, String dir, String filename,
      int firstChannel, int channels) {
    final cId = patchId.toNativeUtf8();
    final cDir = dir.toNativeUtf8();
    final cFile = filename.toNativeUtf8();
    try {
      return fork.pdOpenPatchRouted(cId, cDir, cFile, firstChannel, channels);
    } finally {
      calloc.free(cId);
      calloc.free(cDir);
      calloc.free(cFile);
    }
  }

  /// Returns the patch's $0, or -1 if [patchId] is unknown or closed.
  int getDollarZero(String patchId) {
    final cId = patchId.toNativeUtf8();
    try {
      return fork.pdGetDollarZero(cId);
    } finally {
      calloc.free(cId);
    }
  }

  /// Close the patch identified by [patchId].
  void closePatch(String patchId) {
    final cId = patchId.toNativeUtf8();
    fork.pdClosePatch(cId);
    calloc.free(cId);
  }

  /// Close all open patches.
  void closeAllPatches() => fork.pdCloseAllPatches();

  /// Send a float to a named PD receiver. Returns 0 on success.
  int sendFloat(String receiver, double value) {
    final cRecv = receiver.toNativeUtf8();
    final result = fork.pdSendFloat(cRecv, value);
    calloc.free(cRecv);
    return result;
  }

  /// Send a bang to a named PD receiver. Returns 0 on success.
  int sendBang(String receiver) {
    final cRecv = receiver.toNativeUtf8();
    final result = fork.pdSendBang(cRecv);
    calloc.free(cRecv);
    return result;
  }

  /// Send a symbol to a named PD receiver. Returns 0 on success.
  int sendSymbol(String receiver, String symbol) {
    final cRecv = receiver.toNativeUtf8();
    final cSym = symbol.toNativeUtf8();
    final result = fork.pdSendSymbol(cRecv, cSym);
    calloc.free(cRecv);
    calloc.free(cSym);
    return result;
  }

  /// Send a list of floats to a named PD receiver. Returns 0 on success.
  int sendList(String receiver, List<double> values) {
    final cRecv = receiver.toNativeUtf8();
    final cValues = _allocFloats(values);
    try {
      return fork.pdSendList(cRecv, cValues, values.length);
    } finally {
      calloc.free(cRecv);
      if (cValues != ffi.nullptr) calloc.free(cValues);
    }
  }

  /// Send a typed message (selector + float args) to a named PD receiver.
  /// Returns 0 on success.
  int sendMessage(String receiver, String selector, List<double> values) {
    final cRecv = receiver.toNativeUtf8();
    final cSel = selector.toNativeUtf8();
    final cValues = _allocFloats(values);
    try {
      return fork.pdSendMessage(cRecv, cSel, cValues, values.length);
    } finally {
      calloc.free(cRecv);
      calloc.free(cSel);
      if (cValues != ffi.nullptr) calloc.free(cValues);
    }
  }

  /// Allocates a native float array holding [values]. Returns `nullptr` for an
  /// empty list — the native side accepts a null pointer when count is 0.
  /// The caller owns the memory and must free it.
  static ffi.Pointer<ffi.Float> _allocFloats(List<double> values) {
    if (values.isEmpty) return ffi.nullptr;
    final ptr = calloc<ffi.Float>(values.length);
    for (var i = 0; i < values.length; i++) {
      ptr[i] = values[i];
    }
    return ptr;
  }

  /// Set the native float hook callback.
  void setFloatHook(
    ffi.Pointer<
      ffi.NativeFunction<ffi.Void Function(ffi.Pointer<Utf8>, ffi.Float)>
    >
    callback,
  ) {
    fork.pdSetFloatHook(callback);
  }

  /// Set the native bang hook callback.
  void setBangHook(
    ffi.Pointer<ffi.NativeFunction<ffi.Void Function(ffi.Pointer<Utf8>)>>
    callback,
  ) {
    fork.pdSetBangHook(callback);
  }
}
