// API Configuration
const API_BASE_URL = 'http://localhost:3000';

// API Helper Functions
const api = {
    // POST request helper
    async post(endpoint, data, requiresAuth = false) {
        const headers = {
            'Content-Type': 'application/json'
        };

        if (requiresAuth) {
            const token = localStorage.getItem('token');
            if (token) {
                headers['Authorization'] = `Bearer ${token}`;
            }
        }

        try {
            const response = await fetch(`${API_BASE_URL}${endpoint}`, {
                method: 'POST',
                headers: headers,
                body: JSON.stringify(data)
            });

            return await response.json();
        } catch (error) {
            console.error('API Error:', error);
            throw error;
        }
    },

    // GET request helper
    async get(endpoint, requiresAuth = true) {
        const headers = {};

        if (requiresAuth) {
            const token = localStorage.getItem('token');
            if (token) {
                headers['Authorization'] = `Bearer ${token}`;
            }
        }

        try {
            const response = await fetch(`${API_BASE_URL}${endpoint}`, {
                method: 'GET',
                headers: headers
            });

            return await response.json();
        } catch (error) {
            console.error('API Error:', error);
            throw error;
        }
    },

    // PUT request helper
    async put(endpoint, data, requiresAuth = true) {
        const headers = {
            'Content-Type': 'application/json'
        };

        if (requiresAuth) {
            const token = localStorage.getItem('token');
            if (token) {
                headers['Authorization'] = `Bearer ${token}`;
            }
        }

        try {
            const response = await fetch(`${API_BASE_URL}${endpoint}`, {
                method: 'PUT',
                headers: headers,
                body: JSON.stringify(data)
            });

            return await response.json();
        } catch (error) {
            console.error('API Error:', error);
            throw error;
        }
    },

    // DELETE request helper
    async delete(endpoint, requiresAuth = true) {
        const headers = {};

        if (requiresAuth) {
            const token = localStorage.getItem('token');
            if (token) {
                headers['Authorization'] = `Bearer ${token}`;
            }
        }

        try {
            const response = await fetch(`${API_BASE_URL}${endpoint}`, {
                method: 'DELETE',
                headers: headers
            });

            return await response.json();
        } catch (error) {
            console.error('API Error:', error);
            throw error;
        }
    }
};

// Auth API Functions
async function register(username, password) {
    return await api.post('/auth/register', { username, password });
}

async function login(username, password) {
    return await api.post('/auth/login', { username, password });
}

// Device API Functions
async function getDevices() {
    return await api.get('/devices');
}

async function pairDevice(deviceId, code) {
    return await api.post('/devices/pair-verify', { deviceId, code }, true);
}

async function deleteDevice(deviceId) {
    return await api.delete(`/devices/${deviceId}`);
}

async function setRelay(deviceId, on) {
    return await api.put(`/devices/${deviceId}/relay`, { on });
}

async function setLed(deviceId, brightness) {
    return await api.put(`/devices/${deviceId}/led`, { brightness });
}
