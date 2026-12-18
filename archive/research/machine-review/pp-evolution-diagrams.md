<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->


# Compact PP64 data paths

Read beside [ADR 0067](../../adr/0067-pp64-evolution.md) and the
[measurements](pp-evolution.md). Unmarked blocks are inherited from the compact
machine. **New** means implemented on this branch. **Trial** is a selectable
experiment. **Deferred** blocks have no production connections.

## 1. Complete machine

```mermaid
flowchart LR
    CPU[CONS-32 32 MHz] --> Bus[32 MHz CSC, 32-bit addresses]
    DMA[Two list engines] --> Bus
    Bus --> RAM[SDRAM controller 128 MHz]
    Bus --> IO[Audio, IRQ, disk and input]
    Bus --> G[Graphics 64 MHz]
    G <--> DDR[MiSTer DDR3 bridge]
    G --> Video[Scaler and display]
```

## 2. Graphics subsystem

```mermaid
flowchart LR
    CPU[MMIO] --> Slots[Banked descriptors and lists]
    Slots --> CP[Command processor]
    CP --> PP[Four lanes]
    CP --> Blit[Blitter]
    PP <--> Band[Band banks]
    Band <--> Blit
    Blit <--> VRAM[DDR3 arbiter]
    VRAM --> TRAM[Managed TRAM or scratch]
    TRAM --> PP
    VRAM --> Scan[Scanout]
    Copper --> Scan
    Palette --> Scan
```

## 3. Dispatch and scoreboard

```mermaid
flowchart LR
    List --> Validate[Validate complete commands]
    Validate --> Walk[Replay per band]
    Walk --> Score{Resource free?}
    Score -->|no| Walk
    Score -->|group| Shade[PP]
    Score -->|transfer| Store[Blitter]
    Shade -->|last result accepted| Credit[Return credit]
    Store -->|completion| Credit
    Credit --> Score
    Score -->|fence drained| Publish[Completion or presentation]
```

## 4. Four-lane execution

```mermaid
flowchart LR
    Groups[Eight live groups] --> I[Oldest eligible PC]
    I --> R[Two synchronous operand reads]
    R --> X[Four ALUs]
    X --> W[FETCH and ALU writeback]
    W -->|advance or loop| Groups
    W --> Retire[Oldest completed group]
    Retire --> Band[32-bit output]
    Sample[Tagged sample] --> R
    Sample --> W
```

## 5. Texture front end

```mermaid
flowchart LR
    Reserve[Group, PC, slot] --> Seed[LIN, AFF or REG]
    Seed --> Norm[Clip or wrap]
    Norm --> Row[New overlapping row multiply]
    Norm -->|release front end| Reserve
    Row --> Sum[Registered offer]
    Sum -->|ready| Cache[64 KiB TRAM, eight slices]
    Cache -->|miss| Refill[128-byte DDR3 refill]
    Refill --> Cache
    Cache --> Tags[In-order replies to reserved slots]
    Trial[Trial XOR set index] -.-> Cache
```

## 6. Dependent coordinates

```mermaid
flowchart TD
    Load[Configuration stream] --> Hazard[New comparison of prior writes with both REG sources]
    Hazard --> Flags[Metadata by PC]
    Flags --> Gate{May reserve ahead?}
    Gate -->|independent REG| Next[PC plus one]
    Gate -->|gap then LIN or AFF| Skip[PC plus two]
    Gate -->|producer or loop| Wait[Wait for retirement]
    Wait --> Current[Current PC]
    Current --> Coord[Read coordinates before FETCH]
    Next --> Coord
    Skip --> Coord
    Coord --> Slots[Two slots per context]
```

## 7. Resident mathematical tables

```mermaid
flowchart LR
    CPU[LIBMATH or guest generator] --> Upload[One upload per resource]
    Upload --> VRAM
    VRAM -->|VTAB| Local[Four 256-byte tables]
    Local -->|four lookups| X[REMAP]
    VRAM -->|VPAL| Shadow[Full or 16-entry update]
    Shadow -->|presentation| Live[Scanout palette]
```

## 8. Packed arithmetic

```mermaid
flowchart LR
    Args[Two 32-bit registers] --> Split[New LIBPP high-bit masks]
    Split --> Low[Isolated low fields]
    Split --> Parity[High-bit parity]
    Low --> ALU[Existing ADD or SUB]
    ALU --> Restore[XOR]
    Parity --> Restore
    Restore --> Out[4, 8 or 16-bit fields]
    Dedicated[Deferred production packed ALU]
```

## 9. Numerical input and output

```mermaid
flowchart LR
    Byte[Byte coordinate] --> Check[New whole-element row check]
    Check --> Gather[New serial byte gather]
    Gather -->|next offset| Gather
    Gather -->|last response| Extend[Zero or sign extension]
    Extend --> ALU[Same-pair ALU]
    ALU --> RESULT
    RESULT --> Pack[1, 2 or 4 accepted words per group]
    Pack --> ENDB[Ordered export with tail mask]
```

## 10. Resident producer and consumer

```mermaid
flowchart LR
    Field[New radial kernel] --> Curve[REMAP]
    Curve --> Band[Numerical band]
    Band -->|ENDB| VRAM[256 by 128 field]
    VRAM -->|ordered managed input| Filter[New horizontal difference and lighting]
    Filter --> Indexed[Indexed band]
    Indexed --> Back[Back page]
    Back --> Flip[Present]
```

## 11. CPU readback

```mermaid
flowchart LR
    VRAM --> FIFO[Download FIFO]
    FIFO -->|ready count| Guard[Guest ownership guard]
    Guard -->|CPU| Load[Word reads]
    Guard -->|DMA| Plan[New one COPY per ready burst]
    Plan --> List[Either channel]
    List -->|new fixed source| FIFO
    FIFO -->|data| List
    List -->|increment destination| RAM
    Load --> RAM
```

## 12. Concurrency and ownership

```mermaid
flowchart LR
    Submit[Working bank lease] --> Job[One token]
    Submit --> CPU[Independent CPU work]
    Job --> PP[Shade next band]
    Job --> Blit[Store prior band]
    PP --> Drain[Completion]
    Blit --> Drain
    Drain --> Read[Optional download]
    Read --> Release[Guarded release]
    Drain --> Release
    Deferred[Deferred inter-job resource queue]
```
