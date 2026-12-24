import Foundation
import Testing
@testable import LauncherCore

@Suite("Game data in iCloud")
struct GameCloudTests {
    /// CloudKit ends a program that has no CloudKit entitlement, as this test run and an ad-hoc
    /// build of the Mac app. So `GameCloud` must not ask CloudKit there.
    @Test func aBuildWithNoCloudKitLeavesCloudKitAlone() async throws {
        let file = FileManager.default.temporaryDirectory.appending(path: "\(UUID().uuidString).dat")
        #expect(try await GameCloud.put(file) == .noAccount)
        #expect(try await GameCloud.get(file) == .noAccount)
        #expect(!FileManager.default.fileExists(atPath: file.path(percentEncoded: false)))
    }

    @Test func aBuildWithNoCloudKitDoesNotSyncTheSaves() async throws {
        let saves = FileManager.default.temporaryDirectory.appending(path: "zelda3-cloud-\(UUID().uuidString)", directoryHint: .isDirectory)
        #expect(try await GameCloud.syncSaves(saves) == nil)
        #expect(!FileManager.default.fileExists(atPath: saves.path(percentEncoded: false)))
    }
}
