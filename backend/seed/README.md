# Demo seed

These JSON files are the initial content of the Relay database.

On startup, the server copies this folder into its data directory (`RELAY_DATA_DIR`,
`backend/Database/` by default) **only if that directory has no `User.json` yet**.
The data directory is ignored by git: runtime changes never touch this seed.

To reset the local database:

```bash
rm -rf backend/Database
```

## Demo accounts

| User | Password |
|------|----------|
| Bob  | pass     |
| Bill | pass     |
| Bull | pass     |
| Jack | pass     |

These credentials are for local demos only. Passwords are stored in clear text
until password hashing lands (see `UPDATE.md`, phase 2).
