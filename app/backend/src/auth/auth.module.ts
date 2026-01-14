import { Module } from '@nestjs/common';
import { JwtModule } from '@nestjs/jwt';
import { PassportModule } from '@nestjs/passport';
import { AuthService } from './auth.service';
import { AuthController } from './auth.controller';
import { UsersService } from '../users/users.service';
import { JwtStrategy } from './jwt.strategy';

@Module({
    imports: [
        PassportModule,
        JwtModule.register({
            secret: process.env.JWT_SECRET || 'changeme',
            signOptions: { expiresIn: '7d' },
        }),
    ],
    providers: [AuthService, UsersService, JwtStrategy],
    controllers: [AuthController],
    exports: [AuthService, UsersService],
})
export class AuthModule { }
