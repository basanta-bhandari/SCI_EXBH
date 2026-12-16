# Managed Parakeet dictation model

LearnHarness can run speech recognition on the computer hosting its server, using **NVIDIA Parakeet TDT 0.6B v3**. Audio is sent from the browser to that server only; Parakeet inference does not call a remote transcription provider. With browser-only access from another device, the server, not that device, runs the model.

The model is not bundled with LearnHarness. An explicit download from dictation settings fetches about 670 MB from Hugging Face and installs it under `<learning data>/dictation/models/parakeet-tdt-0.6b-v3-int8`. The download verifies the exact size and SHA-256 of each file before publishing the completed directory. The same settings can cancel a download or remove the installed model. The server runs inference in an isolated child process through sherpa-onnx; the child exits when idle or when the server exits. This is process isolation for reliability, not a sandbox.
