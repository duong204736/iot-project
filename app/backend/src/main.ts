import 'reflect-metadata';
import { NestFactory } from '@nestjs/core';
import { AppModule } from './app.module';
import { join } from 'path';

async function bootstrap() {
    const app = await NestFactory.create(AppModule);
    app.enableCors();

    // Serve frontend static files from ../frontend
    const server = app.getHttpAdapter().getInstance();
    server.use(require('express').static(join(process.cwd(), '..', 'frontend')));

    await app.listen(3000);
    console.log('Server listening on http://localhost:3000');
}

bootstrap();
