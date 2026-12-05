# Moocow-EMS
Production Grade Prediction Market EMS

# Building the Project

Configure and generate build files in `build/`
```
cmake -B build
```

Compile
```
cmake --build build
```

# High Level Design
```mermaid
flowchart LR
    UI[UI process]

    subgraph ENGINE[Engine process]
        OE[Order Entry]
        OM[Order Manager<br/>single thread, owns all order state]
        R[Router]
        GK[Kalshi Gateway]
        GP[Polymarket Gateway]
        GX["... Gateway"]
        GY["... Gateway"]
        J[(Journal)]
    end

    SIM[(Sim venues<br/>or real exchanges)]

    UI -->|new, modify, suspend, cancel| OE
    OE --> OM
    OM --> R
    R --> GK & GP & GX & GY
    GK & GP & GX & GY <--> SIM
    GK -->|acks, fills| OM
    GP -->|acks, fills| OM
    GX -->|acks, fills| OM
    GY -->|acks, fills| OM
    OM -->|order updates| UI
    R ~~~ J
    OM -->|every event| J
```
