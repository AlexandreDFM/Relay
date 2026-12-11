# Demo seed

These JSON files (in the v1 data format) are the demo content of Relay.

On first start, when its SQLite database has no user yet, the server imports them into the
database (`RELAY_DB_PATH`, `backend/Database/relay.db` by default). If the data directory
(`RELAY_DATA_DIR`) holds v1 files of its own (`User.json`, …), those are imported instead.
Passwords are hashed with Argon2id during the import; the database is ignored by git.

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

These credentials are for local demos only. Accounts created in the app need a password of at
least 8 characters.
