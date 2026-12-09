# StEXsim: Stock Exchange Simulator

StEXsim is an agent-based stock market simulator written in C++20. Thousands of players with different strategies trade 2,400 tickers on real order books for a simulated year. Prices aren't drawn from a formula: they come from the trades those players make.

A default run has 10,000 players, takes about 6 to 7 seconds in a Release build, and can be repeated exactly from its seed.

## What it does

- **Order-driven prices:** every ticker has its own order book with limit orders, price-time priority, partial fills, order expiry and fees.
- **Five trading strategies:** noise traders, momentum traders, value investors, RNN traders and investment banks.
- **Company fundamentals:** each ticker has an intrinsic value that drifts daily, takes occasional shocks and pays quarterly dividends.
- **Risk rules:** short selling, initial and maintenance margin, forced liquidation and bankruptcy.
- **A trained neural strategy:** RNN traders train at startup on a price history CSV that you can regenerate.
- **Console reports:** a price chart with Bollinger Bands, a leaderboard, results by strategy and a histogram of the top performers.

## Results from one run

Everything in this section comes from a single run with `--seed 42` on Windows. The same seed gives different numbers on Linux; see [Reproducibility](#reproducibility).

### Top 3 players

| Rank | Player | Strategy | Return | Final net worth |
|---|---|---|---|---:|
| 1 | Player4795 | Value | 134.20% | $507,428.48 |
| 2 | Player7720 | Value | 130.22% | $394,018.30 |
| 3 | Player514 | Value | 118.17% | $123,937.87 |

The leaderboard covers retail players only; investment banks are left out.

### Results by strategy

```text
================================================================================
                  TYPOLOGY BANKRUPTCY & MEDIAN RETURN SUMMARY
================================================================================
Typology         Total   Bankrupt  Bankrupt %     Median (All)     Median (Surv)
--------------------------------------------------------------------------------
1: Noise          2539          0       0.00%           12.97%            12.97%
2: Momentum       2441          0       0.00%           -1.58%            -1.58%
3: Value          2454          0       0.00%           24.38%            24.38%
4: RNN            2563          0       0.00%            7.13%             7.13%
--------------------------------------------------------------------------------
ALL RETAIL        9997          0       0.00%            9.98%             9.98%
================================================================================
```

### Price charts

In these charts, `*` is the price, `=` is the 5-day moving average, and `+` marks the Bollinger Bands. The x-axis is the day.

A normal run prints one chart, for the ticker with the widest gap between its high and low. The four below were drawn with the same `Plotter` and Bollinger Band settings, from the same run.

**Largest gain: `MLWH`, $30.61 to $70.35 (2.30x).** High $70.35, low $30.61, final intrinsic value $56.80.

```text
+71.1------------------------------------------------------|
|                                                         *|
|                                                        +=|
|                                                       **+|
|                                                      +=  |
+60.9                                                  *+  |
|                                                    +*+   |
|                                                    *+    |
|                                                  **+     |
+50.6                                             *++      |
|                                                *+        |
|                              **==*******+  ****+         |
|                    **********+ **++ +  +***++            |
|                 ***++                                    |
+40.4           **+                                        |
|               +                                          |
|              *                                           |
|  *****++  ***+                                           |
|**    +****+                                              |
+30.1^1-------^92------------^184----------^275--------^366|
```

**Median ticker: `KIE`, $41.72 to $49.60 (1.19x).** High $55.22, low $41.34, final intrinsic value $50.57.

```text
+55.7------------------------------------------------------|
|                               +      +                   |
|                             **=        + +               |
|                            *  ***+  *=*  * ++            |
|                                = =+ +*=**=**=            |
+52.1                       *    + ***  ++   +**+          |
|                           =      +       +   +=+         |
|                       +   +                   *= +     *+|
|                      **+ *                     **      =*|
+48.5           +     += =*                      + =**+**++|
|              +**+   *+ *+                           =+   |
|             +*+   **+                            *  *    |
|             *+  **+                                      |
|           +*+   +                                        |
+44.9 +    +*                                              |
|    *=   **+                                              |
|    =****                                                 |
|* **                                                      |
| *+ +                                                     |
+41.3^1-------^92------------^184----------^275--------^366|
```

**Largest fall: `MCS`, $12.46 to $6.41 (0.51x).** High $15.08, low $6.41, final intrinsic value $7.01.

```text
+15.2------------------------------------------------------|
|                                                          |
|          **=+ +                                          |
|         *+ ****= +                                       |
|        *=      ******+     +                             |
+13.0* **++           +*  + *                              |
|****+*                +****+=                             |
|                            *                             |
| +                           +                            |
+10.8                         *=                           |
|                              *=                          |
|                               **+                        |
|                                 *                        |
|                                  *=***=                  |
+8.5                                *  +**+                |
|                                         **=              |
|                                           ******++       |
|                                               + ***+ ==* |
|                                                   +****+*|
+6.3^1--------^92------------^184----------^275--------^366|
```

**Market shock: `QPW`, $28.50 to $20.43 (0.72x).** A shock cut its intrinsic value by 15% on day 226, the largest in this run between days 60 and 300. High $33.10, low $19.91, final intrinsic value $20.54.

```text
+34.5------------------------------------------------------|
|                                                          |
|                                                          |
|        =    + ++    * +       + ***                      |
|      +*****=****=***+*=*  ******+                        |
+30.9+**+    *+   *+    * =*+                              |
|   **+                   *+                               |
|  *+                                +                     |
|**+                                 *                     |
+27.2                                +* **+                |
|                                      *++*+               |
|                                          *+              |
|                                           *              |
|                                            = + =+        |
+23.5                                        ******+       |
|                                             +    = *     |
|                                                  ** *    |
|                                                   + +*=**|
|                                                       *+ |
+19.9^1-------^92------------^184----------^275--------^366|
```

### Across several seeds

These ranges cover seeds 42 to 46:

| Measure | Range |
|---|---|
| Median ticker gain | 1.18x to 1.19x |
| Largest ticker gain | 2.27x to 2.57x |
| Tickers up more than 5x | 0 |
| Average price / intrinsic value | 1.12 |
| Typical daily volatility per ticker | 0.82% to 0.83% |
| Retail bankruptcies | 0 |
| Median return: Value | 24.2% to 26.9% |
| Median return: Noise | 12.2% to 13.0% |
| Median return: RNN | 6.8% to 8.1% |
| Median return: Momentum | -1.6% to -5.5% |

## Quick start

The simulator runs in a terminal on both Windows and Linux. Its charts and reports are plain text, so it also works over SSH and on servers with no desktop.

### Ubuntu

You need a C++20 compiler and Git. This has been tested on Ubuntu 26.04 with g++ 15.2, running under WSL. Older releases may work, but the compiler must support `std::jthread`.

```bash
sudo apt update
sudo apt install build-essential git
```

Build and run from the repository folder:

```bash
git clone https://github.com/achitan/StEXsim.git
cd StEXsim
g++ -std=c++20 -O2 -pthread *.cpp -o StockExchangeSim
./StockExchangeSim --seed 42
```

The program looks for `rnn_training_data.csv` in the current folder and then next to the executable. A run takes about 6 seconds in the test setup above.

### Windows

You need Visual Studio 2026 (version 18) with the **Desktop development with C++** workload, which provides the `v145` toolset.

Open `StockExchangeSim.slnx`, select **Release | x64**, and run it. To build from a Developer PowerShell instead:

```powershell
msbuild StockExchangeSim.vcxproj /p:Configuration=Release /p:Platform=x64
```

```powershell
.\x64\Release\StockExchangeSim.exe --seed 42
```

The build copies `rnn_training_data.csv` next to the executable. A Debug build also works, but it is much slower: startup training takes about 16 seconds instead of about 0.5, and a full run takes about 5 minutes.

## Command line

| Option | What it does |
|---|---|
| `--seed <n>` | Runs with this seed. Without it, a random seed is chosen and printed so you can repeat the run. |
| `--training-data <path>` | Uses this CSV instead of `rnn_training_data.csv`. |
| `--generate-training-data` | Regenerates the training CSV and exits. `--training-data` sets where it is written. |

The market size and run length are set in `StockExchangeSim.cpp` (`no_tickers`, `no_players`, `tradingDays`).
## How the market works

### The starting market

| | Starting values |
|---|---|
| Tickers | Exactly the requested number, with unique random names of 3 letters. A duplicate name is replaced by a new name one letter longer. 100,000 to 1,000,000 shares, priced $1 to $50, with an intrinsic value within ±12% of that price |
| Investment banks (first 3 players) | $50M to $200M, half of it invested evenly across all tickers |
| Retail players | $1,000 to $1,000,000, 40% to 60% of it invested across 8 random tickers, with a strategy chosen at random |

Starting holdings can't exceed a ticker's shares outstanding.

### One simulated day

1. Pay dividends, on days 90, 180, 270 and 360.
2. Check margin and queue any forced orders, in parallel.
3. Apply fundamental drift and market shocks.
4. Forecast every ticker once per RNN model, then let every player decide and place orders, in parallel.
5. Match orders on every book.
6. Find insolvent players in parallel and declare them bankrupt.
7. Record prices.

### Strategies

Momentum, Value and RNN traders each follow a fixed watchlist of up to 100 tickers. Noise, Momentum and RNN traders also have a 12.5% daily chance of selling 10% to 25% of a random holding instead of following their strategy.

| Strategy | Buys when | Sells when | Short sells | Orders last |
|---|---|---|---|---|
| **1: Noise** | 95% of its actions, on a random ticker, spending $50 to 20% of cash | 5% of its actions, on a random ticker | Yes | 3 days |
| **2: Momentum** | Spends 25% of cash on the watchlist's top gainer over 16 days, if that gain is above 0.5% | Only through the random trim | No | 2 days |
| **3: Value** | Price is below 0.98x intrinsic value; spends 25% of cash, or 33% below 0.90x | A holding is above 1.30x intrinsic value; sells 35%, or 75% above 1.60x. Otherwise shorts the most overvalued watchlist ticker above 1.30x, selling 1/12 of cash in value | Yes | 3 days to sell, 5 to buy |
| **4: RNN** | Predicted next-day rise is above 0.5%; spends 25% of cash | Predicted fall is below -0.5%; sells 1/12 of cash in value, which can open a short | Yes | 3 days |
| **5: Investment bank** | Every 10 days, up to 8 tickers below 0.88x intrinsic value, deploying up to 4% of cash | Every 10 days, trims 20% of up to 8 holdings above 1.45x | No | 10 days |

Value traders and banks also keep their prices anchored to fundamentals: they won't bid above intrinsic value or ask below 1.02x of it. The exception is a Value trader buying a ticker it is short, whose bid isn't capped.

### Order matching

- Orders are priced at the last trade price ±3%, chosen at random.
- The highest bid meets the lowest ask, and earlier orders win ties.
- Trades execute at the midpoint of the two limit prices. Each side pays a 0.05% fee.
- Books are matched in rotating passes of up to 4 trades per ticker, so liquidity spreads across the market. The daily limit is the larger of 5,000 trades or twice the number of players.
- If a player's own orders would match each other, the bid is cancelled.
- Purchases can't take cash below zero, except for the part of an order that closes a short position.

### Fundamentals and events

- Intrinsic value drifts daily by a random amount averaging +0.02%, with a 0.6% standard deviation.
- Each ticker has a 1% daily chance of a shock, with a 30-day cooldown. A shock moves intrinsic value by up to ±15% and immediately moves the price by 65% of that.
- Dividends pay 0.5% of intrinsic value per share each quarter. Short sellers pay this amount rather than receive it.

### Risk rules

| Rule | Condition | What happens |
|---|---|---|
| Initial margin | Opening a short | Net worth must be at least 50% of total short exposure after the trade |
| Maintenance margin | Net worth below 25% of short exposure | All shorts are covered and all longs sold, using orders priced 3% through the market that expire the same day |
| Negative cash | Cash below zero, with margin still above the maintenance level | A proportional slice of every long is sold, enough to bring cash back above zero |
| Bankruptcy | Net worth below zero at the end of the day | The player is out and their positions move to a clearing ledger, so total shares still balance |

Forced orders still need a counterparty, so they may not fill if the book has no opposing orders.

## RNN traders and training data

RNN traders use a small recurrent network with 8 hidden units that reads up to 32 daily returns and predicts the next one.

At every start, the simulator:

1. Loads `rnn_training_data.csv`, and stops with an error if the file is missing or malformed.
2. Trains 8 models in parallel, each from its own starting weights and random sample of the data (Adam, truncated backpropagation through time, returns clipped to ±20%).
3. Assigns one model to each RNN trader, so traders can disagree with each other. Traders sharing a model read the same daily forecast table rather than each running the model themselves.

The CSV holds 10 independent simulated years (seeds 1000 to 1009) with 250 randomly chosen tickers per year, about 915,000 rows and 19 MB:

```text
seed,ticker,day,price
1000,AAC,0,35.9224
1000,AAC,1,35.9224
```

The generating market has **no RNN traders**, so the data reflects a market from before fast prediction algorithms.

Regenerate the file after changing market behaviour. It takes about a minute, and writes to the current folder unless you pass `--training-data`:

```bash
./StockExchangeSim --generate-training-data
```

```powershell
.\x64\Release\StockExchangeSim.exe --generate-training-data
```

The committed file was generated on Windows, and a file generated on Linux has different contents. The simulator can train on either.

Next-day returns are hard to predict, so expect a weak signal. On a held-out year with the current data, the ensemble's R² was 0.012 and its sign accuracy 58.9%, against 57.5% for always predicting a rise.

## Code layout

| File | Purpose |
|---|---|
| `StockExchangeSim.cpp` | Command line, simulation loop and reports |
| `Market` | Market setup, daily sequence, dividends, order placement and price history |
| `MarketMechanics` | Order books, matching, fees and pre-trade cash and margin checks |
| `MarketEvent` | Fundamental drift and shocks |
| `Player` | Strategies, portfolio, margin calls and bankruptcy |
| `Ticker` | Price, shares outstanding and intrinsic value |
| `RNNTraining` | Training data loading and generation, and model training |
| `TechnicalAnalyzer` | The RNN model, plus SMA and Bollinger Band calculations |
| `ParallelFor.h` | Shared worker thread pool |
| `SimRandom.h` | Seeded random number streams |
| `Plotter` | ASCII line charts and histograms |
| `MarketException.h` | Simulator exception type |

## Reproducibility

All randomness comes from streams derived from one seed, with a separate stream per player, so results shouldn't depend on the number of threads. The same seed has given identical results across repeated runs and between Debug and Release builds on the same machine. The same is true on Linux with g++, where repeated runs also match.

Results don't match between Windows and Linux for the same seed, because the two standard libraries implement random distributions and string hashing differently. Summary results stay similar: on seed 42, the median Value return is 24.38% on Windows and 25.56% on Linux. Other machines haven't been compared.

## Known limitations

- **Value traders dominate:** they have the highest median return on all five seeds tested, and on seed 42 all of the top 100 players are Value traders. Momentum traders' median return is negative.
- **Value traders rarely close shorts:** they have no rule for taking profit, so a short stays open until a margin call or until they happen to buy that ticker. Almost all of them still hold shorts at the end of a year, so part of their return is unrealized.
- **RNN traders trade actively but earn little:** about 29% to 48% of them added to a position during the year, and their median return is below Noise traders'. The signal is weak, and their activity is very sensitive to the 0.5% trigger.
- **Mild overvaluation:** prices end the year about 12% above intrinsic value on average.
- **Thin trading:** on a typical day, about 68% of tickers don't change price, and only about 14% of shares outstanding start out held by any player. The rest aren't available to trade.
- **Forced orders can stall:** a margin call on a ticker with no sell orders can't fill.
- **Fixed share counts:** there are no share issues, buybacks or delistings.
- **No automated tests** are included yet.

## License

Released under the MIT License. See [LICENSE.txt](LICENSE.txt).
