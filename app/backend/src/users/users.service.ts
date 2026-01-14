import { Injectable, OnModuleInit } from '@nestjs/common';
import * as fs from 'fs';
import * as path from 'path';

type User = { id: string; username: string; password: string };

@Injectable()
export class UsersService implements OnModuleInit {
    private users = new Map<string, User>();
    private next = 1;
    private dataDir = path.join(process.cwd(), 'data');
    private file = path.join(this.dataDir, 'users.json');

    onModuleInit() {
        try {
            if (!fs.existsSync(this.dataDir)) fs.mkdirSync(this.dataDir, { recursive: true });
            if (fs.existsSync(this.file)) {
                const raw = fs.readFileSync(this.file, 'utf8');
                const arr: User[] = JSON.parse(raw || '[]');
                for (const u of arr) {
                    this.users.set(u.id, u);
                }
                const max = arr.reduce((m, r) => Math.max(m, Number(r.id) || 0), 0);
                this.next = max + 1;
            }
        } catch (e) {
            console.error('Failed to load users.json', e.message);
        }
    }

    private save() {
        try {
            if (!fs.existsSync(this.dataDir)) fs.mkdirSync(this.dataDir, { recursive: true });
            fs.writeFileSync(this.file, JSON.stringify(Array.from(this.users.values()), null, 2), 'utf8');
        } catch (e) {
            console.error('Failed to save users.json', e.message);
        }
    }

    async create(username: string, password: string) {
        const id = String(this.next++);
        const user: User = { id, username, password };
        this.users.set(id, user);
        this.save();
        return user;
    }

    async findById(id: string) {
        return this.users.get(id) || null;
    }

    async findByUsername(username: string) {
        for (const u of this.users.values()) {
            if (u.username === username) return u;
        }
        return null;
    }
}
