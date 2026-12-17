# 01 - Hello World

## Objective
Verify the Zephyr development environment on the nRF52840 DK and explore the runtime and memory using the nRF connect debugger.

</br></br>

## Implementation

A minimal Zephyr application was built, flashed, and verified through the serial console.
```c
while(1){
    printk("Hello Sejun\n");
    k_sleep(K_SECONDS(1));
}
```

</br></br>

## Zephyr / nRF52840 Notes

### Kernel Threads

Using the nRF debugger, I observed that even this minimal application runs within the Zephyr kernel environment.

The Thread Viewer showed:
- 'main' - application thread
- 'idle' - kernel idle thread

This provided a first look at how application execution is managed by the Zephyr scheduler.

</br></br>

### Memory Inspection

FLASH and RAM were inspected while the application was paused.

The program instructions and read-only data, including "Hello Sejun!" string, could be located in FLASH.

This was useful for connecting the compiled application with the actual nRF52840 memory layout.

</br></br>

## Result
![Serial Output](../images/hello1.png)

</br>

![Memory Debugging](../images/hello2.png)
