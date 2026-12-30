# Journey in Perspectives releases

After pushing completed changes, rebuild the Windows installer from the pushed commit with a new version using `package.ps1`. Run `test-installer.ps1` on a clean account. Publish `build/JourneyInPerspectivesSetup.exe` to a new stable GitHub release tagged at that commit and mark it latest. Include its SHA-256 in the release notes.

The public download at https://alreadyhere.training/journeys/latest follows the latest GitHub release. Verify the public download matches the tested installer by SHA-256. Keep credentials, private collections and build output out of Git.
