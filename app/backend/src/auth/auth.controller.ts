import { Body, Controller, Post, Request, UseGuards } from '@nestjs/common';
import { AuthService } from './auth.service';
import { UsersService } from '../users/users.service';
import { JwtAuthGuard } from './jwt-auth.guard';

@Controller('auth')
export class AuthController {
    constructor(
        private authService: AuthService,
        private usersService: UsersService,
    ) { }

    @Post('register')
    async register(@Body() body: { username: string; password: string }) {
        const user = await this.authService.register(body.username, body.password);
        return { id: user.id, username: user.username };
    }

    @Post('login')
    async login(@Body() body: { username: string; password: string }) {
        const user = await this.usersService.findByUsername(body.username);
        if (!user || user.password !== body.password) {
            return { error: 'Invalid credentials' };
        }
        return this.authService.login(user);
    }
}
