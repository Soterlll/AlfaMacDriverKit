@main
private enum DiagnosticFeatureGateTests {
  static func main() {
    #if DIAGNOSTICS_UI_ENABLED
      precondition(DiagnosticFeatureGate.enabled)
    #else
      precondition(!DiagnosticFeatureGate.enabled)
    #endif
  }
}
