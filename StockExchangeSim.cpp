#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <random>
#include <algorithm>

#include "Player.h"
#include "Ticker.h"
#include "Market.h"
#include "Plotter.h"
#include "TechnicalAnalyzer.h"
#include "MarketException.h"

unsigned int Market::date = 0;

int main() {
	long no_tickers = 2400;
	long no_players = 10000;
	try {
		Market market(no_tickers, no_players);

		std::cout << "Starting Stock Exchange Simulation with " << no_tickers
			<< " Tickers and " << no_players << " Players...\n" << std::endl;

		// Build O(1) ticker lookup index (m_tickerV order stays fixed across the run)
		const auto& initialTickers = market.getTickers();
		std::unordered_map<std::string, size_t> tickerIndex;
		tickerIndex.reserve(initialTickers.size());
		for (size_t i = 0; i < initialTickers.size(); ++i) {
			tickerIndex[initialTickers[i].getName()] = i;
		}

		// 1. Record initial net worth for all players before the simulation starts
		const auto& startPlayers = market.getPlayers();
		std::vector<double> initialNetWorths(startPlayers.size(), 0.0);
		for (size_t i = 0; i < startPlayers.size(); ++i) {
			initialNetWorths[i] = startPlayers[i].calculateNetWorth(initialTickers, &tickerIndex);
		}

		// 2. Run simulation loop for 365 trading days
		const int tradingDays = 365;
		for (int day = 1; day <= tradingDays; ++day) {
			std::cout << "Simulating day " << day << "...";
			market.updateMarket();
			std::cout << "done." << std::endl;
		}

		// 3. Find an active ticker for Bollinger Bands chart overlay
		std::vector<double> targetTickerPrices;
		std::string selectedTickerName = "None";

		double buffRatio = 1.;
		for (const auto& ticker : market.getTickers()) {
			std::string tName = ticker.getName();
			std::vector<double> history = market.getTickerPriceHisto(tName);

			if (history.size() > 1) {
				double minP = *std::min_element(history.begin(), history.end());
				double maxP = *std::max_element(history.begin(), history.end());

				if ((maxP / minP) > buffRatio) {
					targetTickerPrices = history;
					selectedTickerName = tName;
					buffRatio = maxP / minP;
				}
			}
		}

		if (targetTickerPrices.size() < 5 && !market.getTickers().empty()) {
			selectedTickerName = market.getTickers()[0].getName();
			targetTickerPrices = market.getTickerPriceHisto(selectedTickerName);
		}

		if (targetTickerPrices.size() < 5) {
			targetTickerPrices = { 50.0, 51.5, 50.2, 53.0, 52.1, 55.4, 54.0, 57.2, 56.5, 60.0 };
			selectedTickerName = "DemoTicker";
		}

		// 4. Calculate Bollinger Bands & Render Price Chart
		BollingerBands bb = TechnicalAnalyzer::calculateBollingerBands(targetTickerPrices, 5, 2.0);

		std::cout << "\n--- ASCII Chart: Prices (" << selectedTickerName << ") ---\n" << std::endl;
		Plotter pricePlotter(60, 20);

		pricePlotter.plot_line(bb.upperBand, '+');
		pricePlotter.plot_line(bb.middleBand, '=');
		pricePlotter.plot_line(bb.lowerBand, '+');
		pricePlotter.plot_line(targetTickerPrices, '*');
		pricePlotter.render();

		std::cout << "\nSimulation completed successfully!" << std::endl;

		// 5. Evaluate Retail Players (Exclude Investment Banks = Typology 5)
		const auto& finalTickers = market.getTickers();
		const auto& finalPlayers = market.getPlayers();

		struct PlayerResult {
			const Player* player;
			double initNW;
			double finalNW;
			double returnPct;
		};

		std::vector<PlayerResult> retailResults;
		retailResults.reserve(finalPlayers.size());

		struct TypologyStats {
			int total = 0;
			int bankrupt = 0;
			std::vector<double> allReturns;
			std::vector<double> survivorReturns;
		};

		std::map<int, TypologyStats> statsByTypology;
		TypologyStats overallRetail;

		for (size_t i = 0; i < finalPlayers.size(); ++i) {
			const auto& p = finalPlayers[i];
			if (p.getBehaviour() == 5) continue;

			double initNW = initialNetWorths[i];
			double finalNW = p.calculateNetWorth(finalTickers, &tickerIndex);
			double returnPct = (initNW > 0.0) ? ((finalNW - initNW) / initNW) * 100.0 : 0.0;

			retailResults.push_back({ &p, initNW, finalNW, returnPct });

			auto& ts = statsByTypology[p.getBehaviour()];
			ts.total++;
			ts.allReturns.push_back(returnPct);
			overallRetail.total++;
			overallRetail.allReturns.push_back(returnPct);

			if (p.isBankrupt()) {
				ts.bankrupt++;
				overallRetail.bankrupt++;
			}
			else {
				ts.survivorReturns.push_back(returnPct);
				overallRetail.survivorReturns.push_back(returnPct);
			}
		}

		// --- LEADERBOARD (TOP 3 BY PERCENTAGE RETURN, EXCLUDING BANKS) ---
		std::sort(retailResults.begin(), retailResults.end(),
			[](const PlayerResult& a, const PlayerResult& b) {
				return a.returnPct > b.returnPct;
			});

		std::cout << "\n=============================================" << std::endl;
		std::cout << "     FINAL LEADERBOARD (TOP 3 RETURN %)      " << std::endl;
		std::cout << "=============================================" << std::endl;

		for (size_t i = 0; i < std::min<size_t>(3, retailResults.size()); ++i) {
			const auto& r = retailResults[i];
			std::cout << i + 1 << ". Player Name: " << r.player->getName()
				<< " | Typology: " << r.player->getBehaviour()
				<< " | Return: " << std::fixed << std::setprecision(2) << r.returnPct << "%"
				<< " | Net Worth: $" << r.finalNW << std::endl;
			std::cout << "---------------------------------------------" << std::endl;
		}

		// --- BANKRUPTCY COUNT & MEDIAN RETURN BY TYPOLOGY ---
		auto computeMedian = [](std::vector<double>& vals) -> double {
			if (vals.empty()) return 0.0;
			std::sort(vals.begin(), vals.end());
			size_t n = vals.size();
			return (n % 2 == 1) ? vals[n / 2] : 0.5 * (vals[n / 2 - 1] + vals[n / 2]);
			};

		const char* typologyNames[5] = { "", "1: Noise", "2: Momentum", "3: Value", "4: RNN" };

		std::cout << "\n================================================================================" << std::endl;
		std::cout << "                  TYPOLOGY BANKRUPTCY & MEDIAN RETURN SUMMARY                   " << std::endl;
		std::cout << "================================================================================" << std::endl;
		std::cout << std::left << std::setw(14) << "Typology"
			<< std::right << std::setw(8) << "Total"
			<< std::setw(11) << "Bankrupt"
			<< std::setw(12) << "Bankrupt %"
			<< std::setw(17) << "Median (All)"
			<< std::setw(18) << "Median (Surv)" << std::endl;
		std::cout << "--------------------------------------------------------------------------------" << std::endl;

		auto printRow = [&](const std::string& label, TypologyStats& s) {
			double bankruptRate = (s.total > 0) ? (100.0 * s.bankrupt / s.total) : 0.0;
			double medAll = computeMedian(s.allReturns);
			double medSurv = computeMedian(s.survivorReturns);

			std::cout << std::left << std::setw(14) << label
				<< std::right << std::setw(8) << s.total
				<< std::setw(11) << s.bankrupt
				<< std::setw(11) << std::fixed << std::setprecision(2) << bankruptRate << "%"
				<< std::setw(16) << medAll << "%"
				<< std::setw(17) << medSurv << "%" << std::endl;
			};

		for (int b = 1; b <= 4; ++b) {
			printRow(typologyNames[b], statsByTypology[b]);
		}
		std::cout << "--------------------------------------------------------------------------------" << std::endl;
		printRow("ALL RETAIL", overallRetail);
		std::cout << "================================================================================" << std::endl;

		// --- HISTOGRAM: BEHAVIORS OF TOP 100 PLAYERS BY PERCENTAGE RETURN ---
		std::vector<double> top100Behaviors;
		std::map<int, int> behaviorCounts = { { 1, 0 },{ 2, 0 },{ 3, 0 },{ 4, 0 } };
		size_t topCount = std::min<size_t>(100, retailResults.size());

		for (size_t i = 0; i < topCount; ++i) {
			int b = retailResults[i].player->getBehaviour();
			top100Behaviors.push_back(static_cast<double>(b));
			behaviorCounts[b]++;
		}

		std::cout << "\n--- Histogram: Behavior Distribution of Top " << topCount << " Players (by Return %) ---" << std::endl;
		std::cout << "Typologies -> 1: Noise (" << behaviorCounts[1] << ") | "
			<< "2: Momentum (" << behaviorCounts[2] << ") | "
			<< "3: Value (" << behaviorCounts[3] << ") | "
			<< "4: RNN (" << behaviorCounts[4] << ")\n" << std::endl;

		Plotter histoPlotter(60, 20);
		histoPlotter.plot_histo(top100Behaviors, 4);
		histoPlotter.render();

	}
	catch (const MarketException& e) {
		std::cerr << "\n[CRITICAL MARKET ERROR] " << e.what() << std::endl;
		return EXIT_FAILURE;
	}
	catch (const std::exception& e) {
		std::cerr << "\n[FATAL ERROR] " << e.what() << std::endl;
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}