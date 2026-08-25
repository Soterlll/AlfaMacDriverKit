import Foundation

@main
private enum AlfaWlanMain {
  static func main() {
    AlfaWlanCLI.runAndExit(CommandLine.arguments)
  }
}
