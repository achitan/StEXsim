#include <iostream>
#include <string>
#include <vector>
#include <map>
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

		std::cout << "Starting Stock Exchange Simulation with " << no_tickers << " Tickers and " << no_players << " Players...\n" << std::endl;

		// 1. Record initial net worth for all players before the simulation starts
		std::map<std::string, double> initialNetWorths;
		const auto& initialTickers = market.getTickers();
		for (const auto& p : market.getPlayers()) {
			initialNetWorths[p.getName()] = p.calculateNetWorth(initialTickers);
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

		// 5. Filter & Evaluate Players (Exclude Investment Banks = Typology 5)
		const auto& finalTickers = market.getTickers();
		std::vector<Player> retailPlayers;

		for (const auto& p : market.getPlayers()) {
			if (p.getBehaviour() != 5) {
				retailPlayers.push_back(p);
			}
		}

		// --- LEADERBOARD (TOP 3 BY PERCENTAGE RETURN, EXCLUDING BANKS) ---
		std::sort(retailPlayers.begin(), retailPlayers.end(), [&](const Player& a, const Player& b) {
			double initA = initialNetWorths[a.getName()];
			double finalA = a.calculateNetWorth(finalTickers);
			double retA = (initA > 0.0) ? (finalA - initA) / initA : 0.0;

			double initB = initialNetWorths[b.getName()];
			double finalB = b.calculateNetWorth(finalTickers);
			double retB = (initB > 0.0) ? (finalB - initB) / initB : 0.0;

			return retA > retB;
			});

		std::cout << "\n=============================================" << std::endl;
		std::cout << "     FINAL LEADERBOARD (TOP 3 RETURN %)      " << std::endl;
		std::cout << "=============================================" << std::endl;

		for (size_t i = 0; i < std::min<size_t>(3, retailPlayers.size()); ++i) {
			const auto& p = retailPlayers[i];
			double finalNW = p.calculateNetWorth(finalTickers);
			double initNW = initialNetWorths[p.getName()];
			double returnPct = (initNW > 0.0) ? ((finalNW - initNW) / initNW) * 100.0 : 0.0;

			std::cout << i + 1 << ". Player Name: " << p.getName()
				<< " | Typology: " << p.getBehaviour()
				<< " | Return: " << returnPct << "%"
				<< " | Net Worth: $" << finalNW << std::endl;
			std::cout << "---------------------------------------------" << std::endl;
		}

		// --- HISTOGRAM: BEHAVIORS OF TOP 100 PLAYERS BY PERCENTAGE RETURN ---
		std::vector<double> top100Behaviors;
		std::map<int, int> behaviorCounts = { { 1, 0 },{ 2, 0 },{ 3, 0 },{ 4, 0 } };
		size_t topCount = std::min<size_t>(100, retailPlayers.size());

		for (size_t i = 0; i < topCount; ++i) {
			int b = retailPlayers[i].getBehaviour();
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