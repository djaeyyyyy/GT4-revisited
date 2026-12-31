# Local builds and tests

For parallel work on macOS or Linux, share the machine with other checkouts.
Initialize the pinned engine, use the checkout's own build directory, then
run each build or test through the [worker pool](docs/BUILDING.md#sharing-a-machine).

```sh
python3 engine/gt3r/tools/with_jobs.py cmake --build build --target gt4r_tests -j @jobs
python3 engine/gt3r/tools/with_jobs.py build/gt4r_tests -j @jobs
```

Build only the targets needed for the change. Use name filters while iterating,
then run the full no-disc and applicable disc suites. Keep disc images, local
settings and captures out of Git. Make engine changes in the engine repository.
