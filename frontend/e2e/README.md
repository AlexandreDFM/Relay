# Mobile end-to-end tests

[Maestro](https://docs.maestro.dev) drives a release build of the app on an iOS simulator or an Android emulator. On the other side of the conversation, `bill.mjs` signs in as Bill. He replies to the phone in real time, and checks that the phone's message, its edit and its deletion all reached him.

| File                        | Content                                                                         |
| --------------------------- | ------------------------------------------------------------------------------- |
| `relay.yaml`                | The suite: runs the flows below in order                                        |
| `flows/login.yaml`          | Fresh install, log in as Bob, Bill shows online                                 |
| `flows/chat.yaml`           | Send, receive Bill's reply, edit and delete with a long press                   |
| `flows/direct-message.yaml` | Open a direct conversation from Home                                            |
| `flows/servers.yaml`        | Wrong invite code; create, invite, add a channel, delete; make Bill an admin    |
| `flows/account.yaml`        | Signed-in devices, password change, deletion refused while Bob owns a server    |
| `flows/profile.yaml`        | Set a display name and a status, then remove them                               |
| `flows/session.yaml`        | The session survives an app restart; logout too                                 |
| `flows/relaunch.yaml`       | Restarts the app on Home, signed in: run first by the flows that follow another |
| `bill.mjs`                  | The other user, and the real-time checks                                        |
| `run.sh`                    | Starts a server on the demo seed and Bill, runs the suite, collects the results |

## Requirements

- Maestro: `brew install mobile-dev-inc/tap/maestro` (or see the Maestro docs), and Java 17.
- A server build: `cd backend && ./build.sh`. The script starts its own server, on a fresh copy of the demo seed, on port 8080: stop any other Relay server first.
- A booted iOS simulator (Xcode) or Android emulator (Android Studio).

## Run

From `frontend/`:

```bash
pnpm e2e:build:ios        # once, and after each change to the app (release build, installed on the booted simulator)
pnpm e2e:ios

pnpm e2e:build:android    # same for the booted emulator
pnpm e2e:android
```

Screenshots and Maestro's logs go to `e2e/output/` (ignored by git). Extra options are passed to `maestro test`, for example `pnpm e2e:ios --device <udid>`.

The first build takes 15 to 25 minutes; later ones are incremental. `expo run` generates the native `ios/` and `android/` folders (ignored by git) and changes the `ios` and `android` scripts in `package.json`: discard that change.

## In CI

The `Nightly` workflow ([.github/workflows/nightly.yml](../../.github/workflows/nightly.yml)) runs the suite every night on an Android emulator (Linux) and an iOS simulator (macOS), and on pull requests that change `e2e/` or the workflow. Run it by hand from the Actions tab. Screenshots and logs are kept as artifacts of the run.

## Notes

- The app is built without `EXPO_PUBLIC_WS_URL`, so it connects to `ws://localhost:8080`. The iOS simulator shares the machine's `localhost`; for Android, `run.sh` forwards the port with `adb reverse`.
- Android release builds refuse unencrypted `ws://` connections. `pnpm e2e:build:android` sets `RELAY_E2E=1`, which allows them through `plugins/withCleartextForE2E.js`. Never ship such a build: store builds are made without it and need a `wss://` server.
- Flows find elements by `testID` (`auth.username`, `chat.input`, `chat.send`, `chat.action.edit`, `confirm-dialog.confirm`, `tab.chats`…) or by visible English text: keep the device in English, or the app language set to English.
- On iOS, the flows answer "Not Now" to the system's offer to save the password. They also close the keyboard by scrolling the conversation, because the keyboard covers the tab bar.
