import { Body, Controller, Delete, Get, Param, Post, Put, Request, UseGuards } from '@nestjs/common';
import { DevicesService } from './devices.service';
import { JwtAuthGuard } from '../auth/jwt-auth.guard';

@Controller('devices')
export class DevicesController {
    constructor(private devices: DevicesService) { }

    @UseGuards(JwtAuthGuard)
    @Get()
    list(@Request() req: any) {
        const userId = req.user.userId;
        return this.devices.listByOwner(userId);
    }

    @UseGuards(JwtAuthGuard)
    @Post('pair')
    pair(@Request() req: any, @Body() body: { code: string }) {
        const userId = req.user.userId;
        const dev = this.devices.pairToUser(body.code, userId);
        if (!dev) return { error: 'Invalid code' };
        return dev;
    }

    @UseGuards(JwtAuthGuard)
    @Post('pair-verify')
    async pairWithVerification(@Request() req: any, @Body() body: { deviceId: string; code: string }) {
        const userId = req.user.userId;

        if (!body.deviceId || !body.code) {
            return { error: 'deviceId and code are required' };
        }

        const dev = await this.devices.pairWithVerification(body.deviceId, body.code, userId);
        if (!dev) {
            return { error: 'Invalid deviceId or pairing code' };
        }

        return dev;
    }

    @UseGuards(JwtAuthGuard)
    @Delete(':id')
    delete(@Request() req: any, @Param('id') id: string) {
        const userId = req.user.userId;
        const ok = this.devices.removeDevice(id, userId);
        return { success: ok };
    }

    @UseGuards(JwtAuthGuard)
    @Put(':id/relay')
    setRelay(@Request() req: any, @Param('id') id: string, @Body() body: { on: boolean }) {
        const userId = req.user.userId;
        const state = this.devices.setRelay(id, userId, !!body.on);
        if (!state) return { error: 'Not found or not allowed' };
        return state;
    }

    @UseGuards(JwtAuthGuard)
    @Put(':id/led')
    setLed(@Request() req: any, @Param('id') id: string, @Body() body: { brightness: number }) {
        const userId = req.user.userId;
        const state = this.devices.setLed(id, userId, body.brightness);
        if (!state) return { error: 'Not found or not allowed' };
        return state;
    }
}
