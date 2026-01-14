import { Injectable, Inject, OnModuleInit } from '@nestjs/common';
import { MqttService } from '../mqtt/mqtt.service';
import * as fs from 'fs';
import * as path from 'path';

type Device = {
    id: string;
    ownerId?: string;
    secret?: string;
    state: { relay: boolean; led: number };
};

@Injectable()
export class DevicesService implements OnModuleInit {
    private devices = new Map<string, Device>();
    private pairCodes = new Map<string, string>();
    private next = 1;
    private dataDir = path.join(process.cwd(), 'data');
    private file = path.join(this.dataDir, 'devices.json');

    constructor(private mqtt: MqttService) { }

    onModuleInit() {
        // ensure data directory and load file
        try {
            if (!fs.existsSync(this.dataDir)) fs.mkdirSync(this.dataDir, { recursive: true });
            if (fs.existsSync(this.file)) {
                const raw = fs.readFileSync(this.file, 'utf8');
                const obj = JSON.parse(raw || '{}');
                const devs: Device[] = obj.devices || [];
                for (const d of devs) {
                    this.devices.set(d.id, d);
                }
                const codes = obj.pairCodes || {};
                for (const k of Object.keys(codes)) this.pairCodes.set(k, codes[k]);
                const max = devs.reduce((m, r) => Math.max(m, Number(r.id) || 0), 0);
                this.next = max + 1;
            }
        } catch (e) {
            console.error('Failed to load devices.json', e.message);
        }

        // listen for pairing announcements and state updates
        this.mqtt.on('pair', (data: any) => {
            if (!data.deviceId || !data.code) return;
            this.pairCodes.set(data.code, data.deviceId);
            if (!this.devices.has(data.deviceId)) {
                this.devices.set(data.deviceId, {
                    id: data.deviceId,
                    secret: data.code,
                    state: { relay: false, led: 0 },
                });
            } else {
                const d = this.devices.get(data.deviceId);
                d.secret = data.code;
            }
            this.save();
            console.log('Pair code registered for device', data.deviceId);
        });

        this.mqtt.on('state', (deviceId: string, data: any) => {
            const dev = this.devices.get(deviceId);
            if (dev) {
                dev.state.relay = !!data.relay;
                dev.state.led = Number(data.led) || 0;
            } else {
                this.devices.set(deviceId, {
                    id: deviceId,
                    state: { relay: !!data.relay, led: Number(data.led) || 0 },
                });
            }
            this.save();
        });
    }

    private save() {
        try {
            if (!fs.existsSync(this.dataDir)) fs.mkdirSync(this.dataDir, { recursive: true });
            const devs = Array.from(this.devices.values());
            const codes: Record<string, string> = {};
            for (const [k, v] of this.pairCodes.entries()) codes[k] = v;
            fs.writeFileSync(this.file, JSON.stringify({ devices: devs, pairCodes: codes }, null, 2), 'utf8');
        } catch (e) {
            console.error('Failed to save devices.json', e.message);
        }
    }

    listByOwner(ownerId: string) {
        const arr = [] as Device[];
        for (const d of this.devices.values()) {
            if (d.ownerId === ownerId) arr.push(d);
        }
        return arr;
    }

    findById(id: string) {
        return this.devices.get(id) || null;
    }

    pairToUser(code: string, ownerId: string) {
        const deviceId = this.pairCodes.get(code);
        if (!deviceId) return null;
        const dev = this.devices.get(deviceId);
        if (!dev) return null;
        dev.ownerId = ownerId;
        this.save();
        return dev;
    }

    /**
     * Pair device with user by verifying deviceID and pairing code
     * @param deviceId The device ID to pair
     * @param code The pairing code to verify
     * @param ownerId The user ID to bind the device to
     * @returns Promise that resolves to the device if successful, null otherwise
     */
    async pairWithVerification(deviceId: string, code: string, ownerId: string): Promise<Device | null> {
        // Check if the pair code exists and matches the device ID
        const storedDeviceId = this.pairCodes.get(code);

        if (!storedDeviceId || storedDeviceId !== deviceId) {
            console.log(`Invalid pair code for device ${deviceId}. Code not found or device ID mismatch.`);
            return null;
        }

        // Get or create the device
        let dev = this.devices.get(deviceId);
        if (!dev) {
            dev = {
                id: deviceId,
                secret: code,
                state: { relay: false, led: 0 },
            };
            this.devices.set(deviceId, dev);
        }

        // Bind device to user
        dev.ownerId = ownerId;
        dev.secret = code;

        this.save();
        console.log(`Device ${deviceId} successfully paired with user ${ownerId}`);
        return dev;
    }

    removeDevice(deviceId: string, ownerId: string) {
        const dev = this.devices.get(deviceId);
        if (!dev) return false;
        if (dev.ownerId !== ownerId) return false;
        this.devices.delete(deviceId);
        this.save();
        return true;
    }

    setRelay(deviceId: string, ownerId: string, on: boolean) {
        const dev = this.devices.get(deviceId);
        if (!dev || dev.ownerId !== ownerId) return null;
        dev.state.relay = on;
        this.mqtt.publish(`g23/${deviceId}/relay`, on ? '1' : '0');
        this.save();
        return dev.state;
    }

    setLed(deviceId: string, ownerId: string, brightness: number) {
        const dev = this.devices.get(deviceId);
        if (!dev || dev.ownerId !== ownerId) return null;
        const b = Math.max(0, Math.min(100, Math.floor(Number(brightness) || 0)));
        dev.state.led = b;
        if (b === 0) dev.state.relay = false;
        this.mqtt.publish(`g23/${deviceId}/brightness`, b.toString());
        this.save();
        return dev.state;
    }
}
