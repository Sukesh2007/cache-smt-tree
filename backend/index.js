// app.js
import express from "express";
import path from "path";
import { fileURLToPath } from "url";
import { execFileSync } from "child_process";
import { spawnSync } from "child_process";
import fs from "fs";

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

const app = express();
const PORT = 4002;


app.use(express.json());

// parse application/x-www-form-urlencoded (for form submissions / URLSearchParams)
app.use(express.urlencoded({ extended: true }));

// Serve static files (CSS, JS, images) from project root
app.use(express.static(path.join(__dirname, "..")));

// catch invalid JSON body parse errors from express.json()
app.use((err, req, res, next) => {
  if (err && err.type === 'entity.parse.failed') {
    console.error('JSON parse error:', err.message);
    return res.status(400).json({ error: 'Invalid JSON', message: err.message });
  }
  next();
});

// Serve HTML page
app.get("/", (req, res) => {
  res.sendFile(path.join(__dirname, "..", "dsaprjt.html"));
});

// Run benchmark
app.post("/run", (req, res) => {
  const numTx = Number(req.body?.num_tx) || 64;
  const cache = Number(req.body?.cache) || 100;
  const executable = path.join(__dirname, "..", "csmt.exe");

  if (!fs.existsSync(executable)) {
    return res.status(500).json({ error: `Executable not found at ${executable}` });
  }

  const args = [String(numTx) , String(cache)];
  const execOpts = {
    cwd: path.dirname(executable),
    windowsHide: true,
    maxBuffer: 50 * 1024 * 1024,
    encoding: 'utf-8'
  };

  try {
    // Use ES Module spawnSync
    const { stdout, stderr, status, error } = spawnSync(executable, args, execOpts);

    if (status !== 0) {
      return res.status(500).json({
        error: error?.message || `Exit code ${status}`,
        stdout,
        stderr
      });
    }

    // Return stdout exactly as printed by the executable
    return res.json({ output: stdout });

  } catch (err) {
    return res.status(500).json({ error: err?.message });
  }
});



app.post("/run-avl", (req , res)=>{
  const numTx = Number(req.body?.num_tx) || 64;
   const cache = Number(req.body?.cache) || 100;
  const executable = path.join(__dirname, "..", "hcsmt.exe");

  if (!fs.existsSync(executable)) {
    return res.status(500).json({ error: `Executable not found at ${executable}` });
  }

  const args = [String(numTx), String(cache)];
  const execOpts = {
    cwd: path.dirname(executable),
    windowsHide: true,
    maxBuffer: 50 * 1024 * 1024,
    encoding: 'utf-8'
  };

  try {
    // Use ES Module spawnSync
    const { stdout, stderr, status, error } = spawnSync(executable, args, execOpts);

    if (status !== 0) {
      return res.status(500).json({
        error: error?.message || `Exit code ${status}`,
        stdout,
        stderr
      });
    }

    // Return stdout exactly as printed by the executable
    return res.json({ output: stdout });

  } catch (err) {
    return res.status(500).json({ error: err?.message });
  }
})

app.post("/run-avl-real",(req , res)=>{
  const numTx = Number(req.body?.num_tx) || 64;
  const cache = Number(req.body?.cache) || 100;
  const executable = path.join(__dirname, "..", "avlcsmt.exe");

  if (!fs.existsSync(executable)) {
    return res.status(500).json({ error: `Executable not found at ${executable}` });
  }

  const args = [String(numTx) , String(cache)];
  const execOpts = {
    cwd: path.dirname(executable),
    windowsHide: true,
    maxBuffer: 50 * 1024 * 1024,
    encoding: 'utf-8'
  };

  try {
    // Use ES Module spawnSync
    const { stdout, stderr, status, error } = spawnSync(executable, args, execOpts);

    if (status !== 0) {
      return res.status(500).json({
        error: error?.message || `Exit code ${status}`,
        stdout,
        stderr
      });
    }

    // Return stdout exactly as printed by the executable
    return res.json({ output: stdout });

  } catch (err) {
    return res.status(500).json({ error: err?.message });
  }
});

app.post("/run-min-heap",(req , res)=>{
  const numTx = Number(req.body?.num_tx) || 64;
   const cache = Number(req.body?.cache) || 100;
  const executable = path.join(__dirname, "..", "minheapcsmt.exe");

  if (!fs.existsSync(executable)) {
    return res.status(500).json({ error: `Executable not found at ${executable}` });
  }

  const args = [String(numTx), String(cache)];
  const execOpts = {
    cwd: path.dirname(executable),
    windowsHide: true,
    maxBuffer: 50 * 1024 * 1024,
    encoding: 'utf-8'
  };

  try {
    // Use ES Module spawnSync
    const { stdout, stderr, status, error } = spawnSync(executable, args, execOpts);

    if (status !== 0) {
      return res.status(500).json({
        error: error?.message || `Exit code ${status}`,
        stdout,
        stderr
      });
    }

    // Return stdout exactly as printed by the executable
    return res.json({ output: stdout });

  } catch (err) {
    return res.status(500).json({ error: err?.message });
  }
});

// Start server
app.listen(PORT, () => {
  console.log(`Server running at http://localhost:${PORT}`);
});
