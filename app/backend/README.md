# IoT Backend (NestJS style, simple prototype)

Features:
- Register and login (JWT)
- Pair device using secret code announced on MQTT topic `pair_code` (send JSON {"deviceId":"id","code":"secret"})
- List/delete devices
- Control device entities: relay on/off and LED brightness (0-255). Commands are published to `devices/{deviceId}/set`.
- Device states are read from `devices/{deviceId}/state` topic (JSON {relay: boolean, led: number}).

Quick start:

1. Install dependencies

```bash
cd backend
npm install
```

2. Start MQTT broker (e.g., Mosquitto) on localhost:1883

3. Run the backend

```bash
npm run start:dev
```

4. API examples:

- Register: POST /auth/register {"username":"u","password":"p"}
- Login: POST /auth/login {"username":"u","password":"p"} -> returns access_token
- List devices: GET /devices (Authorization: Bearer <token>)
- Pair device: POST /devices/pair {"code":"the-secret"}
- Set relay: PUT /devices/{id}/relay {"on":true}
- Set led: PUT /devices/{id}/led {"brightness":128}

Notes:
- Storage is in-memory (for prototype). Replace with a DB for persistence.
- MQTT broker URL can be set via `MQTT_URL` environment variable.
- JWT secret via `JWT_SECRET` env var.
