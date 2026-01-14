import { Module } from '@nestjs/common';
import { AuthModule } from './auth/auth.module';
import { DevicesModule } from './devices/devices.module';
import { MqttModule } from './mqtt/mqtt.module';

@Module({
    imports: [MqttModule, AuthModule, DevicesModule],
})
export class AppModule { }
