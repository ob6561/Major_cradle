const express    = require('express');
const http       = require('http');
const { Server } = require('socket.io');
const path       = require('path');
const { Bonjour } = require('bonjour-service');

const app    = express();
const server = http.createServer(app);
const io     = new Server(server);
const bonjour = new Bonjour();

app.use(express.json());
app.use(express.static(path.join(__dirname, 'public')));

/* ---- mDNS Advertisement ---- */
bonjour.publish({ name: 'cradle', type: 'http', port: 3000 });

/* ---- In-memory activity log (last 20 events) ---- */
const activityLog = [];

function addLog(message, type = 'info') {
  const entry = {
    time: new Date().toLocaleTimeString(),
    message,
    type
  };
  activityLog.unshift(entry);          // newest first
  if (activityLog.length > 20) activityLog.pop();
}

/* ---- Receive data from ESP32 ---- */
app.post('/data', (req, res) => {
  const { temperature, moisture, amplitude, crying, servoActive } = req.body;

  // Build activity log entries
  if (crying)      addLog('🔴 Crying detected', 'alert');
  if (servoActive) addLog('🔵 Cradle swing activated', 'action');

  // Broadcast to all dashboard clients
  io.emit('sensorUpdate', {
    temperature,
    moisture,
    amplitude,
    crying,
    servoActive,
    activityLog,
    timestamp: new Date().toLocaleTimeString()
  });

  res.sendStatus(200);
});

/* ---- Cleanup on exit ---- */
process.on('SIGINT', () => {
  bonjour.unpublishAll(() => process.exit());
});

server.listen(3000, '0.0.0.0', () => {
  console.log('Dashboard running at http://localhost:3000');
  console.log('Also reachable at  http://cradle.local:3000');

  // Print network IP for reference
  const nets = require('os').networkInterfaces();
  for (const name of Object.keys(nets)) {
    for (const net of nets[name]) {
      if (net.family === 'IPv4' && !net.internal) {
        console.log(`Network IP:         http://${net.address}:3000`);
      }
    }
  }
});
