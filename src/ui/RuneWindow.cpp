// The Runesmith's forging window. It only offers recipes; Item::forgeRune checks
// and pays for them, so the rules live in one place.

#include "../main.hpp"
#include "../game.hpp"
#include "../stat.hpp"
#include "../items.hpp"
#include "../player.hpp"
#include "../net.hpp"
#include "../interface/interface.hpp"
#include "../content/ContentManager.hpp"
#include "GameUI.hpp"
#include "Button.hpp"
#include "Field.hpp"
#include "RuneWindow.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
constexpr int rows = 15;
constexpr int rowHeight = 30;
constexpr int width = 440;
constexpr int height = 100 + rows * rowHeight;
const char* const font = "fonts/pixel_maz_multiline.ttf#16#2";

struct State
{
	bool open = false;
	bool upgrading = false;
	int page = 0;
	Uint32 target[rows] = {}; // uid of the gem or rune each row would use
} state[MAXPLAYERS];

struct Row
{
	std::string icon, text, action;
	Uint32 uid = 0; // 0 when the row cannot be used
};

const Overhaul::ItemDefinition* rune(int type)
{
	const auto& defs = Overhaul::package().items;
	const auto it = defs.find(type);
	return it != defs.end() && !it->second.gem.empty() ? &it->second : nullptr;
}

// Only a Runesmith with a working kit sees any of this.
const Overhaul::ClassDefinition* smith(int player)
{
	const auto* def = Overhaul::classDefinition(client_classes[player]);
	if ( !def || !def->runeCost || !players[player]->isLocalPlayer() || !players[player]->entity || !stats[player] )
	{
		return nullptr;
	}
	for ( node_t* n = stats[player]->inventory.first; n; n = n->next )
	{
		const Item* item = static_cast<Item*>(n->element);
		if ( item->type == TOOL_TINKERING_KIT && item->status > BROKEN ) { return def; }
	}
	return nullptr;
}

Item* gemFor(int player, const std::string& gem)
{
	for ( node_t* n = stats[player]->inventory.first; n; n = n->next )
	{
		Item* item = static_cast<Item*>(n->element);
		if ( item->identified && itemCategory(item) == GEM && gem == itemNameStrings[item->type + 2]
			&& !itemIsEquipped(item, player) ) { return item; }
	}
	return nullptr;
}

int scrap(int player)
{
	int total = 0;
	for ( node_t* n = stats[player]->inventory.first; n; n = n->next )
	{
		Item* item = static_cast<Item*>(n->element);
		if ( item->type == TOOL_MAGIC_SCRAP && !itemIsEquipped(item, player) ) { total += item->count; }
	}
	return total;
}

std::string shortText(const std::string& tooltip)
{
	std::string line = tooltip.substr(0, tooltip.find('\n'));
	const size_t suffix = line.find(" per rank");
	if ( suffix != std::string::npos ) { line.erase(suffix, 9); } // the Upgrade tab shows ranks
	return line;
}

std::vector<Row> buildRows(int player, bool upgrading, int cost)
{
	std::vector<Row> result;
	const bool paid = scrap(player) >= cost;
	if ( !upgrading )
	{
		for ( const auto& entry : Overhaul::package().items )
		{
			const auto& def = entry.second;
			if ( def.gem.empty() ) { continue; }
			Item* gem = gemFor(player, def.gem);
			std::string name = def.gem.substr(4); // after "gem_"
			name[0] = static_cast<char>(toupper(static_cast<unsigned char>(name[0])));
			Row row{ def.icon, name + ": " + shortText(def.tooltip), !gem ? "No gem" : !paid ? "No scrap" : "Forge", 0 };
			if ( gem && paid ) { row.uid = gem->uid; }
			result.push_back(row);
		}
		return result;
	}
	for ( node_t* n = stats[player]->inventory.first; n; n = n->next )
	{
		Item* item = static_cast<Item*>(n->element);
		const auto* def = rune(item->type);
		if ( !def || !item->identified ) { continue; }
		Row row{ def->icon, def->name + " [T" + std::to_string(item->runeRank() - 1) + "]", "Upgrade", item->uid };
		if ( def->maxTier >= 0 && item->runeRank() > def->maxTier ) { row.action = "Max"; row.uid = 0; }
		else if ( itemIsEquipped(item, player) ) { row.action = "Worn"; row.uid = 0; }
		else if ( item->status == BROKEN ) { row.action = "Broken"; row.uid = 0; }
		else if ( !gemFor(player, def->gem) ) { row.action = "No gem"; row.uid = 0; }
		else if ( !paid ) { row.action = "No scrap"; row.uid = 0; }
		result.push_back(row);
	}
	return result;
}

void deselect(Widget& widget)
{
	if ( widget.isSelected() ) { widget.deselect(); }
}

Button* makeButton(Frame* frame, const char* name, SDL_Rect pos, const char* text, void (*callback)(Button&))
{
	auto button = frame->addButton(name);
	button->setSize(pos);
	button->setText(text);
	button->setFont(font);
	button->setColor(makeColor(78, 55, 38, 255));
	button->setHighlightColor(makeColor(130, 96, 60, 255));
	button->setTextColor(makeColor(255, 255, 255, 255));
	button->setTextHighlightColor(makeColor(255, 230, 170, 255));
	button->setBorder(1);
	button->setBorderColor(makeColor(151, 115, 58, 255));
	button->setHideGlyphs(true);
	button->setHideKeyboardGlyphs(true);
	button->setHideSelectors(true);
	button->setMenuConfirmControlType(0);
	button->setOwner(frame->getOwner());
	button->setCallback(callback);
	button->setTickCallback(deselect);
	return button;
}

Field* makeField(Frame* frame, const char* name, SDL_Rect pos, Field::justify_t justify)
{
	auto field = frame->addField(name, 96);
	field->setSize(pos);
	field->setFont(font);
	field->setHJustify(justify);
	field->setVJustify(Field::justify_t::CENTER);
	field->setTextColor(makeColor(255, 255, 255, 255));
	return field;
}

Frame* createWindow(int player)
{
	auto window = gameUIFrame[player]->addFrame("rune window");
	window->setOwner(player);
	window->setHollow(false);
	window->setBorder(0);
	window->setColor(makeColor(29, 16, 11, 245));

	makeField(window, "title", SDL_Rect{ 0, 4, width, 26 }, Field::justify_t::CENTER)->setText("Runes");
	makeButton(window, "close", SDL_Rect{ width - 32, 4, 26, 26 }, "X", [](Button& button) {
		state[button.getOwner()].open = false;
		Player::soundCancel();
	});
	makeButton(window, "forge tab", SDL_Rect{ 8, 34, 209, 28 }, "Forge", [](Button& button) {
		state[button.getOwner()].upgrading = false;
		state[button.getOwner()].page = 0;
		playSound(139, 64);
	});
	makeButton(window, "upgrade tab", SDL_Rect{ 223, 34, 209, 28 }, "Upgrade", [](Button& button) {
		state[button.getOwner()].upgrading = true;
		state[button.getOwner()].page = 0;
		playSound(139, 64);
	});

	for ( int i = 0; i < rows; ++i )
	{
		const int y = 68 + i * rowHeight;
		const std::string n = std::to_string(i);
		window->addImage(SDL_Rect{ 8, y + 1, 28, 28 }, 0xffffffff, "", ("icon " + n).c_str());
		makeField(window, ("text " + n).c_str(), SDL_Rect{ 40, y, 310, rowHeight }, Field::justify_t::LEFT);
		makeButton(window, ("row " + n).c_str(), SDL_Rect{ width - 86, y + 2, 78, 26 }, "", [](Button& button) {
			const int player = button.getOwner();
			const int row = atoi(button.getName() + 4);
			const Uint32 uid = state[player].target[row];
			if ( !uid || !smith(player) ) { return; }
			for ( node_t* n = stats[player]->inventory.first; n; n = n->next )
			{
				Item* item = static_cast<Item*>(n->element);
				if ( item->uid == uid )
				{
					item->forgeRune(player);
					break; // forging may remove inventory nodes
				}
			}
		});
	}

	makeField(window, "footer", SDL_Rect{ 8, height - 30, 290, 26 }, Field::justify_t::LEFT);
	makeButton(window, "more", SDL_Rect{ width - 86, height - 30, 78, 26 }, "More", [](Button& button) {
		++state[button.getOwner()].page;
		playSound(139, 64);
	});
	return window;
}

void updateWindow(int player, Frame* window, int cost)
{
	State& s = state[player];
	const int x = players[player]->camera_virtualx1() + 4;
	const int y = players[player]->camera_virtualy1()
		+ std::max(0, (players[player]->camera_virtualHeight() - height) / 2);
	window->setSize(SDL_Rect{ x, y, width, height });

	const auto list = buildRows(player, s.upgrading, cost);
	const int pages = std::max(1, (static_cast<int>(list.size()) + rows - 1) / rows);
	s.page %= pages;
	for ( int i = 0; i < rows; ++i )
	{
		const std::string n = std::to_string(i);
		const size_t index = s.page * rows + i;
		const Row row = index < list.size() ? list[index] : Row{};
		auto icon = window->findImage(("icon " + n).c_str());
		icon->path = row.icon;
		icon->disabled = row.icon.empty();
		window->findField(("text " + n).c_str())->setText(row.text.c_str());
		auto button = window->findButton(("row " + n).c_str());
		button->setText(row.action.c_str());
		button->setInvisible(row.action.empty());
		button->setTextColor(row.uid ? makeColor(255, 255, 255, 255) : makeColor(130, 120, 110, 255));
		s.target[i] = row.uid;
	}
	if ( s.upgrading && list.empty() )
	{
		window->findField("text 0")->setText("You carry no runes.");
	}
	const std::string footer = "Magic scrap: " + std::to_string(scrap(player)) + "  (cost " + std::to_string(cost) + ")";
	window->findField("footer")->setText(footer.c_str());
	window->findButton("more")->setInvisible(pages < 2);
}
}

void RuneWindow::update(int player)
{
	if ( player < 0 || player >= MAXPLAYERS || !players[player] || !gameUIFrame[player] )
	{
		return;
	}
	State& s = state[player];
	const auto* def = smith(player);
	auto& tinker = GenericGUI[player].tinkerGUI;

	// The button that opens the window sits under the tinkering window.
	Frame* opener = gameUIFrame[player]->findFrame("rune opener");
	Frame* base = tinker.tinkerFrame ? tinker.tinkerFrame->findFrame("tinker base") : nullptr;
	const bool offer = def && tinker.bOpen && base && !tinker.tinkerFrame->isDisabled();
	if ( offer )
	{
		if ( !opener )
		{
			opener = gameUIFrame[player]->addFrame("rune opener");
			opener->setOwner(player);
			opener->setHollow(false);
			opener->setBorder(0);
			makeButton(opener, "open runes", SDL_Rect{ 0, 0, 160, 34 }, "Runes", [](Button& button) {
				const int player = button.getOwner();
				GenericGUI[player].closeGUI();
				state[player].open = true;
				state[player].upgrading = false;
				state[player].page = 0;
				playSound(139, 64);
			});
		}
		const SDL_Rect outer = tinker.tinkerFrame->getSize();
		const SDL_Rect inner = base->getSize();
		const int bottom = players[player]->camera_virtualy1() + players[player]->camera_virtualHeight();
		opener->setSize(SDL_Rect{ outer.x + inner.x + 87,
			std::min(outer.y + inner.y + inner.h + 4, bottom - 34), 160, 34 });
	}
	if ( opener ) { opener->setDisabled(!offer); }

	// Closing the inventory or opening another menu closes the window.
	if ( !def || players[player]->shootmode || GenericGUI[player].isGUIOpen() )
	{
		s.open = false;
	}
	Frame* window = gameUIFrame[player]->findFrame("rune window");
	if ( s.open )
	{
		if ( !window ) { window = createWindow(player); }
		window->setDisabled(false);
		updateWindow(player, window, def->runeCost);
	}
	else if ( window )
	{
		window->setDisabled(true);
	}
}
