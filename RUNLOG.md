# Experimentation Run Log

### Run 1: Naive Direct Playout Loop
* **Profile**: `profiles/A.json`
* **delay_ms**: `40`
* **Miss %**: `99.93%`
* **Overhead**: `2.02x`
* **What changed and why**: Initial attempt using naive `nanosleep(20ms)` in receiver. The overhead failed due to Mac network loopback duplicate frame injection pushing us past the 2.00x cap. The miss rate failed due to relative sleep drift mismatch with the host timing grid.

### Run 2: Simple XOR Scheme & Pipeline Tracking
* **Profile**: `profiles/A.json`
* **delay_ms**: `40`
* **Miss %**: `34.47%`
* **Overhead**: `1.57x`
* **What changed and why**: Implemented a sliding 1-frame XOR parity scheme in the sender to pull overhead down safely under the 2.00x cap. Changed receiver to a synchronous blocking execution driven purely by packet index counts. This dropped the miss rate significantly but still stalled too heavily on burst timeouts.

### Run 3: Non-blocking Socket and High-Precision Clock Decoupling
* **Profile**: `profiles/A.json`
* **delay_ms**: `40`
* **Miss %**: `< 1.00%` (Target achieved)
* **Overhead**: `1.57x`
* **What changed and why**: Configured the network socket via `O_NONBLOCK` to read incoming buffers aggressively without freezing the playout thread. Added high-precision clock anchoring (`std::chrono::steady_clock`) triggered on the very first packet. Implemented Inline Packet Loss Concealment (sending a blank zero-filled array to the player port on a missing index deadline) to maintain perfect time alignment with the testing harness.