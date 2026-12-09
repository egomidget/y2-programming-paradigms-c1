# Use of Generative AI, Tools and Other Resources
## Generative AI
I used Claude Opus 5 (Anthropic, model `claude-opus-5[1m]`) to help implement my design in C, which is my weakest area. The design was my own: on day one I chose the allocation algorithm, the explicit free list, the block layout and sizes, and the magic values. I used the AI as a pair programmer, describing one function at a time, then testing and hand-editing the output for style and ordering. I challenged anything I couldn't explain, which caught several incorrect suggestions. Because the work was iterative, there are no single clean prompts to report; instead, every AI-assisted commit is marked `AI:` or `AI-CODE`.

## References
- **Kernighan and Ritchie** [^kr]: the K&R storage allocator, a free list of blocks with headers, first-fit search and merging of adjacent free blocks.
- **Bryant and O'Hallaron** [^csapp]: boundary tags, explicit free lists, splitting and coalescing, and the utilisation measures used in my analysis.
- **Arpaci-Dusseau and Arpaci-Dusseau** [^ostep]: splitting, coalescing and fit policies for free-space management.
- **Kerrisk** [^kerrisk]: how `malloc` and `free` work on Linux and how heap corruption happens, which shaped my fault handling.
- **Hexspeak** [^hexspeak]: choosing readable 8-hex-digit magic values.

No code was copied from these sources; I adapted their ideas to my own design.