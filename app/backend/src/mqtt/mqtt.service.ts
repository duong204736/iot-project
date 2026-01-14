import { Injectable, OnModuleInit } from '@nestjs/common';
import { connect, MqttClient } from 'mqtt';
import { EventEmitter } from 'events';

@Injectable()
export class MqttService extends EventEmitter implements OnModuleInit {
    private client: MqttClient;
    private pendingPairRequests = new Map<string, { code: string, resolve: (valid: boolean) => void, timer: NodeJS.Timeout }>();

    onModuleInit() {
        const url = process.env.MQTT_URL || 'mqtt://broker.hivemq.com:1883';
        this.client = connect(url);

        this.client.on('connect', () => {
            console.log('Connected to MQTT broker', url);
            this.client.subscribe('g23/pair_code');
            this.client.subscribe('g23/devices/+/state');
            this.client.subscribe('g23/+/pair_code');
        });

        this.client.on('message', (topic, payload) => {
            try {
                const msg = payload.toString();

                // General pair code announcement: g23/pair_code
                if (topic === 'g23/pair_code') {
                    const data = JSON.parse(msg);
                    this.emit('pair', data);
                }
                // Device state updates: g23/devices/{deviceId}/state
                else if (topic.startsWith('g23/devices/')) {
                    const match = topic.match(/^g23\/devices\/([^/]+)\/state$/);
                    if (match) {
                        const deviceId = match[1];
                        const data = JSON.parse(msg);
                        this.emit('state', deviceId, data);
                    }
                }
                // Device-specific pair code: g23/{deviceId}/pair_code
                else {
                    const match = topic.match(/^g23\/([^/]+)\/pair_code$/);
                    if (match) {
                        const deviceId = match[1];
                        // Check if there's a pending pair request for this device
                        const pending = this.pendingPairRequests.get(deviceId);
                        if (pending) {
                            const receivedCode = msg.trim();
                            const isValid = receivedCode === pending.code;
                            clearTimeout(pending.timer);
                            this.pendingPairRequests.delete(deviceId);
                            pending.resolve(isValid);
                        }
                    }
                }
            } catch (e) {
                console.error('Invalid MQTT message', topic, e.message);
            }
        });
    }

    publish(topic: string, payload: any) {
        const str = typeof payload === 'string' ? payload : JSON.stringify(payload);
        this.client.publish(topic, str);
    }

    /**
     * Verify if the provided pair code matches the one published by the device
     * @param deviceId The device ID to verify
     * @param code The pairing code to verify
     * @param timeoutMs Timeout in milliseconds (default: 5000)
     * @returns Promise that resolves to true if code is valid, false otherwise
     */
    verifyPairCode(deviceId: string, code: string, timeoutMs: number = 5000): Promise<boolean> {
        return new Promise((resolve) => {
            // If there's already a pending request for this device, clean it up
            const existing = this.pendingPairRequests.get(deviceId);
            if (existing) {
                clearTimeout(existing.timer);
                existing.resolve(false);
            }

            // Set up timeout
            const timer = setTimeout(() => {
                this.pendingPairRequests.delete(deviceId);
                resolve(false);
            }, timeoutMs);

            // Store the pending request
            this.pendingPairRequests.set(deviceId, { code, resolve, timer });

            // Request the device to publish its pair code
            this.publish(`g23/${deviceId}/request_pair_code`, {});
        });
    }
}
