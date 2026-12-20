# MVP scope

Playable loop: explore one forest map -> collect wood/stone/food -> fight basic zombies -> keep hunger/thirst above zero -> save locally.

Included foundation:
- Runtime-generated prototype environment and placeholder pixel-style sprites
- Keyboard movement for editor testing
- On-screen action buttons for Android
- Three pickup categories
- Basic zombie chase and attack
- Local JSON save data stored through PlayerPrefs
- Android build entry point and GitHub Actions workflow

Not yet included:
- Finished hand-drawn sprite sheets and animation frames
- Full crafting recipes and building placement UI
- Proper joystick implementation (current MVP has action buttons; movement can be tested with keyboard in editor)
- Multiple maps, quests, sound, boss fights, localization, controller rebinding
- Production-grade save migration and balancing
