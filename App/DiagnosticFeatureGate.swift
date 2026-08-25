enum DiagnosticFeatureGate {
  #if DIAGNOSTICS_UI_ENABLED
    static let enabled = true
  #else
    static let enabled = false
  #endif
}
