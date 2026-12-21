# Plan

Redo preemption so that it shares timers
Apic should have sharing mechanism so that it schedules the next one

How to handle awakening?
- Core that puts it to sleep is also in charge of the interrupt to awaken that thread

