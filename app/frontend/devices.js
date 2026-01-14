// Check authentication on page load
if (!checkAuth()) {
    // Will be redirected by checkAuth function
}

// Logout button handler
document.getElementById('logoutBtn').addEventListener('click', logout);

// Pair device form handler
document.getElementById('pairForm').addEventListener('submit', async (e) => {
    e.preventDefault();

    const deviceId = document.getElementById('deviceId').value;
    const pairCode = document.getElementById('pairCode').value;

    try {
        const result = await pairDevice(deviceId, pairCode);

        if (result.error) {
            showMessage('pairMessage', result.error, 'error');
        } else if (result.id) {
            showMessage('pairMessage', 'Device paired successfully!', 'success');
            document.getElementById('deviceId').value = '';
            document.getElementById('pairCode').value = '';
            // Reload devices list
            await loadDevices();
        } else {
            showMessage('pairMessage', 'Failed to pair device.', 'error');
        }
    } catch (error) {
        showMessage('pairMessage', 'An error occurred while pairing the device.', 'error');
    }
});

// Load and display devices
async function loadDevices() {
    try {
        const devices = await getDevices();
        const devicesList = document.getElementById('devicesList');

        if (!devices || devices.length === 0) {
            devicesList.innerHTML = '<p class="no-devices">No devices found. Pair a device to get started.</p>';
            return;
        }

        devicesList.innerHTML = devices.map(device => createDeviceCard(device)).join('');

        // Attach event listeners to device controls
        attachDeviceListeners();
    } catch (error) {
        console.error('Error loading devices:', error);
        document.getElementById('devicesList').innerHTML = '<p class="error">Failed to load devices.</p>';
    }
}

// Create device card HTML
function createDeviceCard(device) {
    const relayStatus = device.state?.relay ? 'ON' : 'OFF';
    const ledBrightness = device.state?.led || 0;

    return `
        <div class="device-card" data-device-id="${device.id}">
            <div class="device-header">
                <h3>Device: ${device.id}</h3>
                <button class="btn btn-danger btn-small delete-btn" data-device-id="${device.id}">Delete</button>
            </div>
            <div class="device-controls">
                <div class="control-group">
                    <label>Relay</label>
                    <div class="relay-control">
                        <span class="status-badge status-${device.state?.relay ? 'on' : 'off'}">${relayStatus}</span>
                        <button class="btn btn-small ${device.state?.relay ? 'btn-secondary' : 'btn-primary'} relay-btn" 
                                data-device-id="${device.id}" 
                                data-action="${device.state?.relay ? 'off' : 'on'}">
                            Turn ${device.state?.relay ? 'OFF' : 'ON'}
                        </button>
                    </div>
                </div>
                <div class="control-group">
                    <label>LED Brightness: <span class="brightness-value">${ledBrightness}%</span></label>
                    <input type="range" 
                           class="led-slider" 
                           min="0" 
                           max="100" 
                           value="${ledBrightness}" 
                           data-device-id="${device.id}">
                </div>
            </div>
        </div>
    `;
}

// Attach event listeners to device controls
function attachDeviceListeners() {
    // Relay button listeners
    document.querySelectorAll('.relay-btn').forEach(btn => {
        btn.addEventListener('click', async (e) => {
            const deviceId = e.target.dataset.deviceId;
            const action = e.target.dataset.action;
            const isOn = action === 'on';

            try {
                await setRelay(deviceId, isOn);
                await loadDevices(); // Reload to show updated state
            } catch (error) {
                alert('Failed to control relay');
            }
        });
    });

    // LED slider listeners
    document.querySelectorAll('.led-slider').forEach(slider => {
        let timeout;

        slider.addEventListener('input', (e) => {
            const value = e.target.value;
            const valueDisplay = e.target.parentElement.querySelector('.brightness-value');
            if (valueDisplay) {
                valueDisplay.textContent = value;
            }
        });

        slider.addEventListener('change', async (e) => {
            const deviceId = e.target.dataset.deviceId;
            const brightness = parseInt(e.target.value);

            try {
                await setLed(deviceId, brightness);
                await loadDevices(); // Reload to show updated state
            } catch (error) {
                alert('Failed to control LED');
            }
        });
    });

    // Delete button listeners
    document.querySelectorAll('.delete-btn').forEach(btn => {
        btn.addEventListener('click', async (e) => {
            const deviceId = e.target.dataset.deviceId;

            if (confirm(`Are you sure you want to delete device ${deviceId}?`)) {
                try {
                    const result = await deleteDevice(deviceId);
                    if (result.success) {
                        await loadDevices(); // Reload devices list
                    } else {
                        alert('Failed to delete device');
                    }
                } catch (error) {
                    alert('An error occurred while deleting the device');
                }
            }
        });
    });
}

// Load devices on page load
loadDevices();
