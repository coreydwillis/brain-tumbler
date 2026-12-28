// Runs ProblemReport.swift on tests/problem-report.json. tests/test_problem_report.py builds and starts it.
import Foundation

@main struct ReadReport {
    static func main() throws {
        let files = try CommandLine.arguments.dropFirst().map { try Data(contentsOf: URL(fileURLWithPath: $0)) }
        let report = try ProblemReport(rules: files[0])
        let example = try JSONSerialization.jsonObject(with: files[1]) as! [String: Any]
        let home = example["home"] as! String
        let pairs = { (name: String) in (example[name] as! [[String]]).map { ($0[0], $0[1]) } }
        var out = pairs("clean").map { report.clean($0.0, home: home) }
        out.append(report.withoutNames(example["log"] as! String))
        out.append(ProblemReport.lastLines(example["long"] as! String, 3))
        out.append(report.changedSettings(example["config"] as! [String: Any]))
        out.append(report.changedSettings([:]))
        out.append(report.compose(facts: pairs("facts"), sections: pairs("sections"), home: home))
        FileHandle.standardOutput.write(try JSONSerialization.data(withJSONObject: out))
    }
}
