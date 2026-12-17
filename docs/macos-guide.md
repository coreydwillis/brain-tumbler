# macOS Crossplay Guide (Windows ↔ macOS & Linux ↔ macOS)

## Why macOS Uses the Windows Build Today
The original GOG/Steam macOS port of *Psychonauts* (2005) is a **32-bit Intel binary**. Apple removed 32-bit app support in **macOS Catalina (10.15)**, so the legacy macOS binary cannot launch on modern Intel or Apple Silicon (M1–M4) Macs.

In **Phase 1**, macOS players run the **Windows PC version** of *Psychonauts* (GOG or Steam) inside **CrossOver**, **Whisky**, **Kegworks**, or **Wine** using our drop-in `dinput8.dll` proxy. Because `psycoopdx` uses a platform-independent UDP wire protocol, **macOS players can play seamlessly in the same lobby with Windows and native Linux players**.

*(In Phase 2, once `DrDecki/psychonauts-decomp` produces a 64-bit native build, `psycoopdx` will ship a native 64-bit Apple Silicon & Intel macOS binary.)*

---

## 3-Step Setup on macOS (Whisky / CrossOver / Wine)

1. **Install Windows *Psychonauts* (GOG or Steam)** into a Wine/CrossOver/Whisky bottle.
2. **Drop `dinput8.dll` and `psycoopdx.ini`** (from `psycoopdx-win32-x86.zip`) into the same folder as `Psychonauts.exe`.
   - Edit `psycoopdx.ini` to set `mode = host` or `mode = client` and `host = <LAN-or-VPN-IP>`.
3. **Enable the `dinput8` DLL override** so Wine loads our proxy DLL instead of its built-in stub:
   - **Whisky / CrossOver:** Bottle Settings -> Libraries / Wine Configuration -> Libraries -> Add `dinput8` set to **`native, builtin`**.
   - **Terminal / Wine CLI:**
     ```bash
     WINEDLLOVERRIDES="dinput8=n,b" wine Psychonauts.exe
     ```

### Firewall & LAN Crossplay Tips
- Allow UDP port `27777` (or your configured `port`) on the host machine.
- For online play across different networks without port forwarding, tools like **Tailscale** or **ZeroTier** work cleanly across macOS, Windows, and Linux until our `PsyNet` relay server lands in Milestone 6.
