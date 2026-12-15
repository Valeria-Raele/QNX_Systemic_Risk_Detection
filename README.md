# QNX_Systemic_Risk_Detection
Integrated system combining Active ETF Consensus Analysis and Intraday Market Risk Monitoring for systemic risk detection and operational alerts. QNX Global Hackathon 2026 – The Power to Shape the World.

The project integrates **US Active ETF Consensus Analysis** with the monitoring of key quantitative financial metrics for **intraday stock market risk**, aiming to identify concentrations of exposure, changes in portfolio positioning and market conditions that may contribute to systemic risk in financial markets.

The research focuses on how risk can build up and spread through chain reactions involving the automated trading and portfolio-rebalancing decisions of large active funds, potentially amplifying market losses and triggering domino effects. We seek to analyse these dynamics and anticipate potential risk propagation by combining the two analytical components within a QNX-based operational engine, incorporating portfolio-weight rebalancing as part of the risk-mitigation process.

The research and mathematical validation were developed in Python, while the resulting operational logic was implemented in C++ for QNX SDP 8.0.

The GitHub repository includes the Jupyter Notebook documenting the full mathematical and analytical development of the project, together with the corresponding outputs of each BOX, providing the research, calculations and validation supporting the proposed approach.

The repository then presents the C++ implementation of the analytical components within the QNX environment, translating the research findings into an operational system.

# Notebook - Technical Documentation

### 1. Data Sources

The analytical framework is built on three external data sources:

| Provider | Data retrieved | Application |
|---|---|---|
| **TickerInside API** | Active ETF metadata, portfolio holdings, underlying assets, quantities, portfolio weights, historical compositions and publication dates. | Reconstruction of ETF portfolio exposures and calculation of Active ETF Consensus. |
| **Yahoo Finance / yfinance** | OHLCV market data (Open, High, Low, Close, Volume), including historical prices and 5-minute intraday observations. | Calculation of intraday market indicators and monitoring of the 50 underlying assets. |
| **AltMountain** | Independent ETF classification and investment management style information. | Verification that the selected funds are actively managed ETFs. |

**TickerInside API**

ETF portfolio data are retrieved through individual fund endpoints, using the following URL structure:

`https://tickerinside.com/api/v1/fund/{ticker}.json`

The API provides the portfolio information used to reconstruct daily ETF exposures and changes in reported weights.

**Yahoo Finance**

Market data are retrieved through the Python `yfinance` library. Intraday observations are collected at 5-minute intervals.

Yahoo Finance imposes limitations on the retrospective availability of intraday data. For this reason, the original observations were consolidated into a historical archive rather than relying on repeated downloads to reproduce the same analytical results.

**AltMountain**

AltMountain is used as an independent classification source to verify the Active/Passive management style of the selected ETFs.

### 2. Historical Dataset and Data Preservation

The reference dataset covers **7 October – 4 December 2026** and includes:

- 34 verified Active ETFs.
- 50 underlying equity assets.
- Historical ETF portfolio compositions and reported weights.
- Historical changes in ETF holdings.
- Five-minute intraday OHLCV market observations.
- Historical correlation and market-risk observations.

The original data acquisition and consolidation process is documented in BOX 0 of the Jupyter notebook.

The consolidated analytical archive is stored in DuckDB:

`ETF_Systemic_Risk_Markets.duckdb`

Original database location used by the notebook:

`/content/drive/MyDrive/ETF_Systemic_Risk_Markets/ETF_Systemic_Risk_Markets.duckdb`

The database contains the historical data used by the subsequent analytical BOXes. The analyses are based on this preserved dataset, avoiding dependence on the limited retrospective availability of intraday market data.

The reference dataset is therefore a fixed historical input for the scientific analyses and their validation.

### 3. Active ETF Consensus — Data Processing and Mathematical Construction

The Active ETF Consensus is constructed from daily changes in the portfolio weights disclosed by the selected Active ETFs.

The underlying portfolio information is collected through TickerInside and organized by ETF, asset and portfolio observation date.

The analytical process includes:

1. Reconstruction of historical portfolio compositions.
2. Identification of changes in the weights assigned to individual assets.
3. Comparison of successive portfolio observations.
4. Separation of genuine portfolio reallocations from changes attributable to market-price movements.
5. Calculation of price-adjusted reallocation residuals.
6. Aggregation of the residual changes across the 34 selected ETFs.
7. Identification of significant individual and collective changes.

The price adjustment is essential: a change in the reported portfolio weight does not necessarily represent an active reallocation by the fund manager, since it can also result from the relative performance of the underlying securities.

The resulting price-adjusted residuals are used to calculate the collective Consensus and identify convergent or unusually significant reallocations.

The statistical methodology developed in BOXES 5 and 6 includes:

- Mean and standard deviation.
- Peak threshold: Mean + 2σ.
- Extreme outlier threshold: Tukey Q3 + 3 IQR.
- Analysis of individual ETF weight changes.
- Analysis of the direction and statistical reliability of portfolio reallocations.
- Net and Gross Consensus measurements.

The fixed denominator of 34 ETFs is retained in the operational Consensus calculation to preserve the original analytical scale.

### 4. Intraday Market Risk Engine

The Intraday Risk Engine processes five-minute OHLCV observations for the 50 underlying assets.

The market data are used to calculate the following indicators.

| Indicator | Technical construction |
|---|---|
| Trend Following | Comparison between SMA9 and SMA18, including the spread and BUY/SELL directional signals. |
| Volume Ratio | Current trading volume compared with the average volume of the preceding 20 bars. |
| Realized Volatility | Realized volatility calculated over 90-minute observation windows. |
| Drawdown | Price decline relative to the progressive high reached during the trading session. |
| Maximum Loss | Maximum loss observed within the AM/PM monitoring windows. |
| Recovery Ratio | Proportion of the preceding decline recovered by the asset. |
| Asset Pair Correlation | Pearson correlation between intraday logarithmic asset returns. |
| Opening Gap | Percentage difference between the current session's opening price and the previous session's closing price. |

The statistical calibration of these indicators is documented in BOXES 9, 10, 11 and 12.

The analysis of correlations covers the 50-asset universe, corresponding to 1,225 possible asset pairs.

### 5. Statistical Calibration and Operational Thresholds

The operational thresholds used by BOX 13 are derived from the preceding statistical analyses.

The principal reference conditions include:

| Indicator | Operational reference |
|---|---|
| Price-adjusted Consensus | Collective activation above 0.034118 percentage points. |
| Extreme Consensus | Tukey threshold above 0.043331 percentage points. |
| Trend Following SELL | SMA9/SMA18 spread below −0.50%. |
| Trend Following BUY | SMA9/SMA18 spread above +0.50%. |
| Realized Volatility | More than 20% of assessable assets above their individual P95, with a 0.39% minimum diagnostic filter. |
| Drawdown | More than 20% of assessable assets above their individual P95. |
| Asset Pair Correlation | Pearson correlation strictly above 0.75. |
| Widespread Correlation | More than 10.83% of valid pairs above the correlation threshold. |
| Minimum Data Coverage | 80%. |

Trend Following and collective signals are evaluated at four New York time checkpoints:

- 11:30 ET
- 13:00 ET
- 14:30 ET
- 16:00 ET

The operational alert logic requires at least two critical intraday risk families, with at least one bearish family represented by Trend SELL or Drawdown.

A single critical intraday family, without an independent Consensus alert or an already active episode, is classified as intraday attention rather than a full operational alert.

### 6. BOX 13 — Integrated Monitoring and Alert Logic

BOX 13 integrates the scientific results of BOXES 1–12 into a single monitoring process.

The preceding BOXes are treated as a frozen, read-only analytical reference. BOX 13 does not modify their original data or recalibrate their historical results.

It combines two complementary monitoring tracks.

**Track 1 — Pre-Alert**

The Pre-Alert mechanism identifies preliminary risk configurations through three channels:

- `RETE_LEVA`: correlation diffusion, exposed ETF capital and network amplification.
- `INTRADAY_RETE`: intraday risk conditions and propagation between assets.
- `CONSENSUS_PREP`: preliminary ETF reallocation signals.

The Pre-Alert identifies emerging conditions and does not constitute a deterministic prediction of an official alert.

**Track 2 — Operational Alert**

The official alert is generated through two independent instruments:

- Active ETF Consensus Alert.
- Intraday Risk Engine.

The Consensus can independently activate the operational alert. The Intraday Risk Engine can also activate it independently when the required combination of critical risk families is present.

The Opening Gap and correlated asset analysis provide additional information for assessing the consistency and potential propagation of the detected risk conditions.

### 7. QNX Implementation

The scientific and statistical framework developed in Python is rebuilt into a C++ implementation designed to run on QNX.

The QNX implementation is organized around the following functional components:

| Component | Responsibility |
|---|---|
| `main.cpp` | Application entry point and execution orchestration. |
| `data_loader` | Loading of the input datasets. |
| `table_parser` | Parsing and interpretation of the input tables. |
| `consensus_engine` | Processing of Active ETF Consensus information. |
| `simulation_engine` | Execution of the monitoring and simulation logic. |
| `monitoring_attribution` | Monitoring, signal attribution and risk assessment. |
| `report_exporter` | Generation and export of execution results. |
| `math_calendar_utils` | Mathematical and trading-calendar utilities. |
| `constants.hpp` | Shared configuration constants. |
| `types.hpp` | Shared data structures and types. |

The project also includes:

- `CMakeLists.txt`
- `qnx.toolchain.cmake`
- C++ header and implementation files.
- Input data required by the QNX application.
- QNX execution output package.
  

### 8. Repository Contents

The GitHub repository preserves the complete research and implementation material required to inspect the project.

| Repository directory | Contents |
|---|---|
| `01_Scientific_Research/Notebook/` | Original Jupyter notebook containing the research framework, data acquisition methodology, mathematical construction, statistical analyses and BOX 13 monitoring logic. |
| `01_Scientific_Research/Box_Outputs/` | ZIP archives containing the outputs of the individual analytical BOXes, including intermediate results and validation evidence. |
| `02_QNX_Implementation/Market_Risk_Engine/` | C++ source code, headers, CMake configuration and QNX toolchain configuration. |
| `02_QNX_Implementation/Data/` | Input datasets supplied to the QNX implementation. |
| `02_QNX_Implementation/QNX_Execution_Output/` | Exported QNX execution package and operational results. |
| `03_Project_Documentation/` | Technical documentation covering architecture, methodology, implementation and validation. |

The notebook and individual BOX outputs document the scientific and mathematical development of the system. The C++ source code and QNX execution package document the implementation and operational simulation.

### 9. Reproducibility

The project separates the historical research dataset from the operational QNX execution.

The research notebook documents the original data sources, acquisition and consolidation process, analytical methodology and statistical calibration.

The archived datasets and BOX outputs preserve the evidence used to construct and validate the operational thresholds.

The QNX implementation uses the prepared input data and C++ components to execute the monitoring logic and generate operational outputs.

