# Last Shelter: Survival

Unity 2D offline survival MVP starter project.

## Requirements
- Unity 6 LTS (6000.0.x recommended)
- Android Build Support, Android SDK & NDK Tools, OpenJDK
- Git

## Open and run
1. Extract this folder.
2. Open Unity Hub -> Add -> select this folder.
3. Open the project and let Unity import.
4. Open `Assets/_Project/Scenes/Bootstrap.unity` if it exists, or press Play from the editor.
5. The MVP builds its prototype world at runtime: player movement, zombies, survival stats, pickups, inventory, combat and a simple shelter zone.

The scene is also generated automatically by the build script if it is missing.

## Controls
- Android: left virtual joystick; right-side ATTACK, PICKUP, BAG and EAT buttons.
- Editor: WASD / arrow keys to move, Space to attack, E to collect nearby resources, I to toggle inventory, F to eat.

## GitHub Actions Android build
The workflow is `.github/workflows/android-build.yml`.
It uses GameCI Unity Builder. Configure these GitHub repository secrets:
- `UNITY_LICENSE`: contents of your Unity license file (GameCI-compatible)
- `UNITY_EMAIL`: Unity account email
- `UNITY_PASSWORD`: Unity account password

Unity licensing and GameCI behavior can change; follow the current GameCI activation documentation if activation fails. Do not commit license files or credentials.

Push to `main` or run Actions manually. The APK is uploaded as an Actions artifact.

## Important scope
This is a playable MVP foundation, not a finished commercial game. Art is generated from simple runtime pixel-style sprites so the project has no external asset/CDN dependency. Replace/expand art, animation, sound, map content, balancing and save migration as the game grows.
