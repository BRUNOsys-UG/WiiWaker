# Build and release

The Firmware workflow on `main` builds the pinned SDK once and uploads
the `WiiWaker-ESP32` artifact (including factory/app firmware and checksums).
Check the build and firmware artifact before publication.

Set Settings → Pages → Source to GitHub Actions. If you restrict the
`github-pages` environment, allow the main branch and v* tags. The workflow
uses contents:write only for release publication and pages:write/id-token:write
only for Pages deployment.

Run Firmware → Run workflow → operation=release on main, supply a version
such as v1.0.0 and the successful build run ID. It verifies artifact provenance,
validates that no firmware input changed, repackages the exact existing
binaries, creates the release and deploys the browser installer. No
recompilation occurs during release promotion.

If the workflow token is blocked by organization policy, grant the required
repository/environment permissions rather than rebuilding the firmware.
The Pages URL is shown by the Pages job after successful deployment.
