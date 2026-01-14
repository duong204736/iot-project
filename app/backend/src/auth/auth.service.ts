import { Injectable } from '@nestjs/common';
import { JwtService } from '@nestjs/jwt';
import { UsersService } from '../users/users.service';

@Injectable()
export class AuthService {
    constructor(
        private usersService: UsersService,
        private jwtService: JwtService,
    ) { }

    async validateUser(username: string, pass: string) {
        const user = await this.usersService.findByUsername(username);
        if (user && user.password === pass) {
            const { password, ...rest } = user;
            return rest;
        }
        return null;
    }

    async login(user: any) {
        const payload = { sub: user.id, username: user.username };
        return { access_token: this.jwtService.sign(payload) };
    }

    async register(username: string, password: string) {
        return this.usersService.create(username, password);
    }
}
