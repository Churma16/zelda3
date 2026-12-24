import Foundation
import Testing
@testable import LauncherCore

@Suite("Save sync")
struct SaveSyncTests {
    /// Two new folders: the game's `saves` and the folder in iCloud.
    private let root = FileManager.default.temporaryDirectory.appending(path: "zelda3-sync-\(UUID().uuidString)", directoryHint: .isDirectory)
    private var saves: URL { root.appending(path: "saves", directoryHint: .isDirectory) }
    private var cloud: URL { root.appending(path: "cloud", directoryHint: .isDirectory) }

    /// Writes a file with a modification time of `age` seconds before a fixed day.
    private func write(_ text: String, to folder: URL, _ name: String, age: TimeInterval) throws {
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let url = folder.appending(path: name)
        try Data(text.utf8).write(to: url)
        try FileManager.default.setAttributes([.modificationDate: Date(timeIntervalSince1970: 1_800_000_000 - age)],
                                              ofItemAtPath: url.path(percentEncoded: false))
    }

    private func read(_ folder: URL, _ name: String) -> String? {
        try? String(contentsOf: folder.appending(path: name), encoding: .utf8)
    }

    private func date(_ folder: URL, _ name: String) -> Date? {
        (try? FileManager.default.attributesOfItem(atPath: folder.appending(path: name).path(percentEncoded: false)))?[.modificationDate] as? Date
    }

    @Test func knowsTheGamesSaveFiles() {
        for name in ["sram.dat", "save0.sav", "save9.sav", "modern-slot1.dat"] { #expect(SaveSync.isSave(name)) }
        for name in ["sram.bak", "save0.backup-2026-12-10.sav", "sram.backup-2026-12-10.dat", "ref", "replaced", ".DS_Store", "save.sav"] {
            #expect(!SaveSync.isSave(name))
        }
    }

    @Test func copiesAFileToTheSideThatLacksIt() throws {
        defer { try? FileManager.default.removeItem(at: root) }
        try write("battery", to: saves, "sram.dat", age: 50)
        try write("state", to: cloud, "save1.sav", age: 80)
        #expect(try SaveSync.run(saves: saves, cloud: cloud) == ["save1.sav"])
        #expect(read(cloud, "sram.dat") == "battery")
        #expect(read(saves, "save1.sav") == "state")
        // A copy has the time of its source, so a second run finds nothing to do.
        #expect(date(cloud, "sram.dat") == date(saves, "sram.dat"))
        #expect(date(saves, "save1.sav") == date(cloud, "save1.sav"))
        #expect(try SaveSync.run(saves: saves, cloud: cloud) == [])
    }

    @Test func theNewerFileWinsAndTheReplacedOneIsKept() throws {
        defer { try? FileManager.default.removeItem(at: root) }
        try write("old here", to: saves, "save0.sav", age: 100)
        try write("new there", to: cloud, "save0.sav", age: 10)
        try write("new here", to: saves, "sram.dat", age: 10)
        try write("old there", to: cloud, "sram.dat", age: 100)
        #expect(try SaveSync.run(saves: saves, cloud: cloud) == ["save0.sav"])
        #expect(read(saves, "save0.sav") == "new there")
        #expect(read(saves.appending(path: "replaced"), "save0.sav") == "old here")
        #expect(read(cloud, "sram.dat") == "new here")
        #expect(read(saves, "sram.dat") == "new here")
        #expect(try SaveSync.run(saves: saves, cloud: cloud) == [])
    }

    @Test func aNewerCopyWithTheSameContentIsNoChange() throws {
        defer { try? FileManager.default.removeItem(at: root) }
        try write("same", to: saves, "save0.sav", age: 100)
        try write("same", to: cloud, "save0.sav", age: 10)
        #expect(try SaveSync.run(saves: saves, cloud: cloud) == [])
        #expect(read(saves.appending(path: "replaced"), "save0.sav") == nil)
        #expect(date(saves, "save0.sav") == date(cloud, "save0.sav"))
    }

    @Test func aNewerSaveGoesIntoTheFileThatIsThere() throws {
        defer { try? FileManager.default.removeItem(at: root) }
        try write("old there", to: cloud, "save0.sav", age: 100)
        try write("new here", to: saves, "save0.sav", age: 10)
        let path = cloud.appending(path: "save0.sav").path(percentEncoded: false)
        let file = try FileManager.default.attributesOfItem(atPath: path)[.systemFileNumber] as? Int
        try SaveSync.run(saves: saves, cloud: cloud)
        #expect(read(cloud, "save0.sav") == "new here")
        #expect(try FileManager.default.attributesOfItem(atPath: path)[.systemFileNumber] as? Int == file)
    }

    @Test func aMarkForAFileNotOnThisDeviceIsNoSave() throws {
        defer { try? FileManager.default.removeItem(at: root) }
        try write("mark", to: cloud, ".save3.sav.icloud", age: 10)
        #expect(try SaveSync.run(saves: saves, cloud: cloud) == [])
        #expect(try FileManager.default.contentsOfDirectory(atPath: saves.path(percentEncoded: false)) == [])
    }

    @Test func leavesOtherFilesAlone() throws {
        defer { try? FileManager.default.removeItem(at: root) }
        try write("backup", to: saves, "sram.bak", age: 10)
        try write("reference", to: saves.appending(path: "ref"), "Chapter 2.sav", age: 10)
        try write("other", to: cloud, "notes.txt", age: 10)
        #expect(try SaveSync.run(saves: saves, cloud: cloud) == [])
        #expect(try FileManager.default.contentsOfDirectory(atPath: cloud.path(percentEncoded: false)) == ["notes.txt"])
        #expect(try FileManager.default.contentsOfDirectory(atPath: saves.path(percentEncoded: false)).sorted() == ["ref", "sram.bak"])
    }

    // The sync with CloudKit (`GameCloud.syncSaves`) uses the same rule on dates alone.
    @Test func aPlanGivesWhatIsNewerHereAndTakesWhatIsNewerThere() {
        let day = Date(timeIntervalSince1970: 1_800_000_000)
        let plan = SaveSync.plan(
            mine: ["sram.dat": day, "save0.sav": day, "save1.sav": day + 0.4, "save2.sav": day + 60, "sram.bak": day],
            theirs: ["save0.sav": day + 60, "save1.sav": day, "save2.sav": day, "save3.sav": day, "modern-slot1.dat": day, "notes.txt": day])
        #expect(plan.give == ["save2.sav", "sram.dat"])
        #expect(plan.take == ["modern-slot1.dat", "save0.sav", "save3.sav"])
    }

    @MainActor @Test func aWholeSyncRunsICloudDriveAgainWhenCloudKitBroughtAFile() async {
        var parts: [String] = []
        let report = await SaveSync.whole(drive: { parts.append("drive"); return parts.count == 1 ? ["sram.dat"] : [] },
                                          cloudKit: { parts.append("cloudKit"); return ["save0.sav"] })
        #expect(parts == ["drive", "cloudKit", "drive"])
        #expect(report == SaveSync.Report(changed: ["save0.sav", "sram.dat"], available: true))
    }

    @MainActor @Test func aWholeSyncRunsICloudDriveOnceWhenCloudKitBroughtNothing() async {
        var parts: [String] = []
        let report = await SaveSync.whole(drive: { parts.append("drive"); return ["sram.dat"] },
                                          cloudKit: { parts.append("cloudKit"); return [] })
        #expect(parts == ["drive", "cloudKit"])
        #expect(report == SaveSync.Report(changed: ["sram.dat"], available: true))
    }

    @MainActor @Test func aPartThatFailsDoesNotHideTheOtherPart() async {
        struct Down: LocalizedError { var errorDescription: String? { "no network" } }
        let report = await SaveSync.whole(drive: { ["save0.sav"] }, cloudKit: { throw Down() })
        #expect(report == SaveSync.Report(changed: ["save0.sav"], available: true, problem: "no network"))
    }

    @MainActor @Test func aDeviceSaysWhenItHasNoICloud() async {
        #expect(await SaveSync.whole(drive: { nil }, cloudKit: { nil }) == SaveSync.Report())
        // An Apple TV has CloudKit only.
        #expect(await SaveSync.whole(drive: { nil }, cloudKit: { [] }) == SaveSync.Report(available: true))
        // This test run has no iCloud entitlement.
        #expect(await SaveSync.runAll(saves: saves) == SaveSync.Report())
    }
}
