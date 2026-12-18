# Moocow-EMS
Prediction Market EMS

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

# Kalshi Gateway

Needs libcurl and OpenSSL headers (`sudo apt install libcurl4-openssl-dev libssl-dev`).

Without `KALSHI_KEY_ID` the gateway runs against a built-in simulator, so the
OM -> gateway pipeline works with no network. To talk to Kalshi (demo by default):

```
export KALSHI_KEY_ID=...                      # API key id from Kalshi
export KALSHI_PRIVATE_KEY_PATH=~/.kalshi/key.pem   # RSA or Ed25519 (Ed25519 signs much faster)
export KALSHI_BASE_URL=https://external-api.demo.kalshi.co   # prod: https://external-api.kalshi.com
export KALSHI_INSTRUMENTS=instruments.csv     # lines of "instrument_id,ticker"
export KALSHI_MAX_ORDER_QTY=1000              # fat-finger limit per order
./build/apps/kalshi_gateway/kalshi_gateway
```

At startup it opens one HTTPS connection, makes a signed balance call to check
the key, and then reuses that connection for every order.

Orders go to Kalshi's Create Order V2 endpoint. V2 only trades the YES book, so:

| Our order        | Sent to Kalshi            |
|------------------|---------------------------|
| Buy YES at p     | `bid` at p                |
| Sell YES at p    | `ask` at p                |
| Buy NO at p      | `ask` at 1 - p            |
| Sell NO at p     | `bid` at 1 - p            |

`Price` is in ticks of $0.0001 (5600 = $0.56). Only limit orders with GTC, IOC or FOK
are sent; market and Day orders are rejected as `NotSupported`. The client order id is
our `OrderId` in decimal.

Not built yet: fills on resting orders (needs Kalshi's `fill` WebSocket channel),
non-blocking sends, and rate limiting.
