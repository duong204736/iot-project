// Check if user is authenticated
function checkAuth() {
    const token = localStorage.getItem('token');
    if (!token) {
        window.location.href = 'login.html';
        return false;
    }
    return true;
}

// Logout function
function logout() {
    localStorage.removeItem('token');
    window.location.href = 'index.html';
}

// Show message helper
function showMessage(elementId, message, type = 'info') {
    const messageEl = document.getElementById(elementId);
    if (messageEl) {
        messageEl.textContent = message;
        messageEl.className = `message message-${type}`;
        messageEl.style.display = 'block';
    }
}

// Register form handler
if (document.getElementById('registerForm')) {
    document.getElementById('registerForm').addEventListener('submit', async (e) => {
        e.preventDefault();

        const username = document.getElementById('username').value;
        const password = document.getElementById('password').value;
        const confirmPassword = document.getElementById('confirmPassword').value;

        if (password !== confirmPassword) {
            showMessage('message', 'Passwords do not match!', 'error');
            return;
        }

        try {
            const result = await register(username, password);

            if (result.id) {
                showMessage('message', 'Registration successful! Redirecting to login...', 'success');
                setTimeout(() => {
                    window.location.href = 'login.html';
                }, 2000);
            } else {
                showMessage('message', result.message || 'Registration failed. Please try again.', 'error');
            }
        } catch (error) {
            showMessage('message', 'An error occurred. Please try again.', 'error');
        }
    });
}

// Login form handler
if (document.getElementById('loginForm')) {
    document.getElementById('loginForm').addEventListener('submit', async (e) => {
        e.preventDefault();

        const username = document.getElementById('username').value;
        const password = document.getElementById('password').value;

        try {
            const result = await login(username, password);

            if (result.access_token) {
                localStorage.setItem('token', result.access_token);
                showMessage('message', 'Login successful! Redirecting...', 'success');
                setTimeout(() => {
                    window.location.href = 'devices.html';
                }, 1000);
            } else {
                showMessage('message', result.message || 'Invalid username or password.', 'error');
            }
        } catch (error) {
            showMessage('message', 'An error occurred. Please try again.', 'error');
        }
    });
}
