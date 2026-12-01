// Run with --game <external MCG root>. All gestures use the same dispatcher as the Android surface.
#include "stdafx.h"
#include "BattlefieldCommands.h"
#include "TouchInput.h"
#include "Localization.h"
#include "MCTest.h"
#include "TestGame.h"
#include "ScreenInput.h"
#include "ai/MCTacticalOrder.h"
#include "appear/MCAppearance.h"
#include "camera/MCMainWindow.h"
#include "camera/MCViewWindow.h"
#include "camera/MCCamera.h"
#include "gui/MCGuiInput.h"
#include "gui/MCGuiSystem.h"
#include "iface/MCCommandParser.h"
#include "iface/MCFriendlyMechIcon.h"
#include "iface/MCMechBar.h"
#include "iface/MCOrderSink.h"
#include "iface/MCTacticalInterface.h"
#include "mission/MCMission.h"
#include "object/MCBattleMech.h"
#include "object/MCCommander.h"
#include "object/MCForces.h"
#include "object/MCGroundVehicle.h"
#include "platform/MCDisplay.h"
#include "platform/MCInput.h"
#include "terrain/MCTacticalMap.h"
#include "terrain/MCTerrain.h"

// The bundled SDL backend's physical driver entry. SDL_PushEvent alone never updates
// SDL_GetKeyboardState, so it cannot reproduce a hardware takeover of the same key.
extern "C" bool SDL_SendKeyboardKey(Uint64, SDL_KeyboardID, int, SDL_Scancode, bool);

namespace {
using namespace TouchInput;
struct Order { bool queued; MCTacticalOrderCode code; bool run, mines; };
struct Orders : MCOrderSink {
    std::vector<Order> log;
    void record(bool queued, const MCTacticalOrder& o) {
        log.push_back({queued, o.Code, o.MoveParams.WayPath.Mode[0] == 1, o.MoveParams.Mode == 1});
    }
    void Give(MCMover&, MCTacticalOrder& o) override { record(false, o); }
    void Give(MCMoverGroup&, MCTacticalOrder& o, std::span<const MCVector3D>) override { record(false, o); }
    void Queue(MCMover&, MCTacticalOrder& o) override { record(true, o); }
    void SendToServer(MCTacticalOrder&, bool, std::span<int32_t>,
                      std::span<const std::weak_ptr<MCMoverGroup>>, bool) override { FAIL_CHECK("Unexpected network order"); }
};

void start(int mission) {
    if (const auto zip = MCTest::Option("localization")) {
        const auto work = MCTest::Option("work");
        REQUIRE(work);
        std::string error;
        auto package = mcloc::Package::Import(std::filesystem::u8path(*zip),
            std::filesystem::u8path(*work) / "packages", error);
        REQUIRE(package);
        auto run = package->PrepareRun(std::filesystem::u8path(*work) / "runs", error);
        REQUIRE(run);
        REQUIRE(mcloc::ActivatePrepared(run->Root(), error));
    }
    REQUIRE(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    REQUIRE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    REQUIRE(MCTestGame::Available());
    REQUIRE(MCTestGame::StartMission(mission));
    REQUIRE(Battlefield::available());
    TouchInput::battlefieldExited();
}
void trigger(const char* id) {
    const auto* cmd = Battlefield::find(id);
    REQUIRE(cmd);
    Battlefield::activate(id);
}
void at(Action action, MCPoint point) {
    float wx, wy;
    MCInput::Display()->LogicalToWindow(point.x + 0.5f, point.y + 0.5f, wx, wy);
    dispatch(action, wx, wy);
}
void click(MCPoint point, bool twice = false) {
    at(Begin, point);
    at(twice ? DoubleTap : Tap, point);
    dispatch(End);
}
MCPoint center(MCGuiObject& object) {
    return {object.GlobalX() + object.Width()/2, object.GlobalY() + object.Height()/2};
}
MCPoint locate(MCMouseTarget target, bool jump = false) {
    auto pane = MainHolder()->GetActivePane();
    auto iface = TacticalInterface();
    for (int y = pane->GlobalY()+12; y < pane->GlobalY()+pane->Height()-12; y += 4) {
        for (int x = pane->GlobalX()+12; x < pane->GlobalX()+pane->Width()-12; x += 4) {
            if (ScreenWindow()->FindObject(x,y) != pane) continue;
            MCGuiEvent event{};
            event.Type = MCGuiEventType::MouseMove;
            event.Target = pane;
            event.X = x;
            event.Y = y;
            iface->UpdateMouseState(event);
            if (iface->MouseTarget == target && (!jump || iface->ForcedOrder == MCForcedOrder::Jump)) return {x,y};
        }
    }
    return {-1,-1};
}
bool selected(const char* id) {
    auto state = Battlefield::snapshot();
    return std::ranges::find(state.selected, Battlefield::find(id)) != state.selected.end();
}
void select(std::shared_ptr<MCMover> mover) {
    auto iface = TacticalInterface();
    iface->ClearMechSelection();
    iface->SelectMech(mover->PartId);
    iface->CommandParser->ClearSubjects();
    iface->CommandParser->AddSubject(mover->PartId);
    iface->UpdateInterface();
    TacticalMap()->UpdateOrderPalette();
}
}

TEST_CASE_ISOLATED("Battlefield commands, selection and input ownership") {
    start(1);
    auto iface = TacticalInterface();
    auto map = TacticalMap();
    auto pane = MainHolder()->GetActivePane();
    auto orders = std::make_shared<Orders>();
    iface->SetOrderSink(orders);
    std::vector<std::shared_ptr<MCFriendlyMechIcon>> icons;
    for (auto icon : iface->MechBar->Buttons())
        if (icon->Active && LockObject(icon->Mover)) icons.push_back(icon);
    REQUIRE(icons.size() >= 2);

    for (const auto* preset : {&MCKeyBindings::Defaults(), &MCKeyBindings::Laptop()}) {
        iface->Keys = *preset;
        click(center(*icons[0]));
        trigger("battle_select_multiple_units");
        REQUIRE(MCInput::IsKeyDown(VK_SHIFT));
        trigger("battle_select_multiple_units");
        CHECK(!Battlefield::pending() && !MCInput::IsKeyDown(VK_SHIFT));
        trigger("battle_select_multiple_units");
        REQUIRE(MCInput::IsKeyDown(VK_SHIFT));
        auto mover = LockObject(icons[1]->Mover);
        auto pos = std::static_pointer_cast<MCViewWindow>(pane)->WorldToWindow(mover->GetAppearance()->GetScreenPos(*pane->GetCamera()));
        MCPoint box{int(pos.X) + pane->GlobalX(), int(pos.Y) + pane->GlobalY()};
        MCPoint from{box.x-13,box.y-13}, to{box.x+13,box.y+13};
        at(Begin, from);
        at(LeftDown, from);
        at(DragThreshold, to);
        at(Move, to);
        REQUIRE(!iface->DragTarget.expired());
        at(LeftUp, to);
        dispatch(End);
        CHECK(iface->IsSelected(icons[0]->PartId));
        CHECK(iface->IsSelected(icons[1]->PartId));

        trigger("battle_link_lance2");
        CHECK(!Battlefield::pending() && !MCInput::IsKeyDown(VK_SHIFT) && !MCInput::IsKeyDown(VK_CONTROL));
        REQUIRE(iface->CurrentMode == MCInterfaceMode::LinkLance2);
        click(center(*icons[0]));
        CHECK(icons[0]->IsPoint && icons[0]->Lance == 1 && icons[1]->Lance == 1);
        trigger("battle_select_lance2");
        orders->log.clear();
        trigger("battle_stop");
        REQUIRE(!orders->log.empty());
        for (auto& order : orders->log) CHECK(order.code == MCTacticalOrderCode::Stop && !order.queued);

        auto unit = locate(MCMouseTarget::OwnMover);
        REQUIRE(unit.x >= 0);
        auto target = LockObject(iface->MouseObject);
        REQUIRE(target);
        trigger("battle_info");
        trigger("battle_info");
        CHECK(!Battlefield::pending() && !MCInput::IsKeyDown('I'));
        trigger("battle_info");
        orders->log.clear();
        at(PointerBegin, unit);
        CHECK(showingPointer() && ownsCursor());
        at(PointerMove, unit);
        dispatch(PointerEnd);
        CHECK(!showingPointer() && orders->log.empty() && Battlefield::pending() == Battlefield::find("battle_info"));
        CHECK(!MCInput::IsKeyDown('I'));
        click(unit, true);
        CHECK(!Battlefield::pending() && !MCInput::IsKeyDown('I'));
        REQUIRE(map->InfoObject.lock());
        CHECK(map->InfoObject.lock()->PartId == static_cast<MCGameObject&>(*target).PartId);
        auto ground = locate(MCMouseTarget::Nothing);
        REQUIRE(ground.x >= 0);
        auto count = orders->log.size();
        trigger("battle_info");
        click(ground);
        CHECK(!Battlefield::pending() && orders->log.size() == count);

        trigger("battle_info");
        // A contact wholly outside the SDL viewport does not consume the waiting command.
        dispatch(Begin, -50, -50);
        dispatch(Tap, -50, -50);
        dispatch(End);
        CHECK(Battlefield::pending() == Battlefield::find("battle_info"));
        // A stationary long press completes a click. A real drag leaves the oneshot armed.
        at(Begin, ground);
        at(LeftDown, ground);
        at(LeftUp, ground);
        dispatch(End);
        CHECK(!Battlefield::pending() && !MCInput::IsKeyDown('I'));
        trigger("battle_info");
        MCPoint dragEnd{ground.x + 20, ground.y + 20};
        at(Begin, ground);
        at(LeftDown, ground);
        at(DragThreshold, dragEnd);
        at(Move, dragEnd);
        at(LeftUp, dragEnd);
        dispatch(End);
        CHECK(Battlefield::pending() == Battlefield::find("battle_info"));
        click(center(*icons[0]));
        CHECK(!Battlefield::pending());
        trigger("battle_attack_conserving_ammo");
        trigger("battle_info");
        at(Begin, ground);
        dispatch(ChordBegin);
        at(RightDown, ground); // timer even if Redux is one frame behind Android
        CHECK(!MCInput::IsKeyDown(VK_RBUTTON));
        auto camera = pane->GetCamera();
        auto old = camera->Position;
        dispatch(Scroll, 35, 22);
        CHECK(camera->Position.X != old.X || camera->Position.Y != old.Y);
        at(RightUp, ground);
        dispatch(End);
        CHECK(Battlefield::pending() == Battlefield::find("battle_info"));
        at(Begin, ground);
        dispatch(ChordBegin);
        dispatch(ChordTap);
        at(RightDown, ground);
        CHECK(!MCInput::IsKeyDown(VK_RBUTTON));
        at(RightUp, ground);
        dispatch(End);
        CHECK(!Battlefield::pending());

        // A real key already held belongs to the keyboard, even if a touch hold borrows it.
        MCScreenInput::RealKeyEvent(SDL_SCANCODE_LSHIFT, true, SDL_KMOD_LSHIFT);
        trigger("battle_select_multiple_units");
        dispatch(PhysicalMouse);
        CHECK(MCInput::IsKeyDown(VK_SHIFT));
        MCScreenInput::RealKeyEvent(SDL_SCANCODE_LSHIFT, false, SDL_KMOD_NONE);
        for (auto physical : {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT}) {
            trigger("battle_select_multiple_units");
            REQUIRE(SDL_SendKeyboardKey(0, 1, 0, physical, true));
            MCInput::PumpMessages();
            dispatch(PhysicalMouse);
            CHECK(!Battlefield::pending() && MCInput::IsKeyDown(VK_SHIFT));
            if (physical == SDL_SCANCODE_RSHIFT) CHECK(!MCInput::IsKeyDown(VK_LSHIFT));
            REQUIRE(SDL_SendKeyboardKey(0, 1, 0, physical, false));
            MCInput::PumpMessages();
            CHECK(!MCInput::IsKeyDown(VK_SHIFT));
        }

        click(center(*icons[0]));
        REQUIRE(iface->AnySelected());
        // A player-defined instant chord goes through the same ordering as a built-in group.
        trigger("battle_select_multiple_units");
        Battlefield::instantChord(iface->Key(MCKeyCommand::LinkLance1));
        CHECK(!Battlefield::pending() && iface->CurrentMode == MCInterfaceMode::LinkLance1);
        trigger("battle_stop");
        trigger("battle_select_multiple_units");
        dispatch(Cancel);
        CHECK(!Battlefield::pending() && !MCInput::IsKeyDown(VK_SHIFT));
        trigger("battle_forced_order");
        GamePaused = true;
        CHECK(battlefieldExited());
        CHECK(!Battlefield::pending() && !iface->ForcingOrder);
        GamePaused = false;
        battlefieldExited();
        trigger("battle_select_multiple_units");
        Mission()->State = MCMissionState::Results;
        CHECK(battlefieldExited() && !Battlefield::pending() && !MCInput::IsKeyDown(VK_SHIFT));
        Mission()->State = MCMissionState::Scenario;
        battlefieldExited();
        // Restore the initial grouping and let the portraits complete their native shuffle.
        trigger("battle_break_lances");
        for (int i=0; i<30; ++i) MCTestGame::RunFrame(1.f/15);
    }
}

TEST_CASE_ISOLATED("Four waypoint holds and native movement buttons") {
    start(5);
    auto iface = TacticalInterface();
    auto map = TacticalMap();
    auto orders = std::make_shared<Orders>();
    iface->SetOrderSink(orders);
    std::shared_ptr<MCBattleMech> mech;
    for (auto icon : iface->MechBar->Buttons()) {
        auto mover = std::dynamic_pointer_cast<MCBattleMech>(LockObject(icon->Mover));
        if (icon->Active && mover && mover->NumJumpJets && mover->GetPilot()) { mech = mover; break; }
    }
    REQUIRE(mech);
    std::shared_ptr<MCGroundVehicle> truck;
    for (int id = MCMover::FirstPartId; id < MCMover::EndPartId; ++id) {
        truck = std::dynamic_pointer_cast<MCGroundVehicle>(GetMoverFromPartId(id));
        if (truck && truck->GetPilot()) break;
    }
    REQUIRE(truck && truck->GetPilot());
    truck->MineLayer = true;
    truck->MinesToLay = 30;
    if (!iface->MechBar->GetButtonFromID(truck->PartId)) iface->AddMech(truck->PartId, NoLance, true, true);

    for (auto preset : {&MCKeyBindings::Defaults(), &MCKeyBindings::Laptop()}) {
        iface->Keys = *preset;
        select(mech);
        trigger("battle_forced_jump");
        auto ground = locate(MCMouseTarget::Nothing, true);
        REQUIRE(ground.x >= 0);
        Battlefield::cancel();

        for (auto id : {"battle_forced_order","battle_forced_run","battle_forced_jump","battle_lay_mines_alternate"}) {
            bool mines = std::string_view(id) == "battle_lay_mines_alternate";
            select(mines ? std::static_pointer_cast<MCMover>(truck) : mech);
            trigger(id);
            REQUIRE(iface->ForcingOrder);
            for (int n : {1,2,3}) {
                orders->log.clear();
                for (int i=0; i<n; ++i) click(ground, i%2 == 1);
                REQUIRE_EQ(orders->log.size(), size_t(n));
                for (auto order : orders->log) {
                    CHECK(order.queued);
                    CHECK(order.code == (std::string_view(id) == "battle_forced_jump" ?
                            MCTacticalOrderCode::JumpToPoint : MCTacticalOrderCode::MoveToPoint));
                    CHECK(order.run == (std::string_view(id) == "battle_forced_run"));
                    CHECK(order.mines == mines);
                }
            }
            for (int i : {6,5}) {
                auto button = map->ToolButtons[i].Lock();
                REQUIRE(button);
                bool wasPushed = button->Pushed;
                bool disabled = button->Disabled;
                auto action = i == 6 ? "battle_run" : "battle_jump";
                trigger(action);
                CHECK(selected(action) == bool(button->Pushed && !button->Disabled));
                CHECK(Battlefield::pending() == Battlefield::find(id) && iface->ForcingOrder);
                if (disabled) {
                    CHECK(button->Pushed == wasPushed && mines && i == 5);
                    continue;
                }
                CHECK(bool(button->Pushed) != wasPushed);
                if (wasPushed) trigger(action);
                REQUIRE(button->Pushed && iface->CurrentMode == button->Action);
                orders->log.clear();
                click(ground, true);
                REQUIRE_EQ(orders->log.size(), size_t(1));
                CHECK(orders->log[0].queued);
                if (i == 5) CHECK(orders->log[0].code == MCTacticalOrderCode::JumpToPoint);
                else CHECK(orders->log[0].run);
                CHECK(Battlefield::pending() == Battlefield::find(id) && iface->ForcingOrder);
            }
            Battlefield::cancel();
            CHECK(!iface->ForcingOrder);
        }
        // Keep using the live binding if the player unbinds the dedicated Ctrl+F alternative.
        select(truck);
        iface->Keys[static_cast<size_t>(MCKeyCommand::LayMinesAlternate)] = MCKeyBindings::NoKey;
        trigger("battle_lay_mines_alternate");
        orders->log.clear();
        click(ground);
        REQUIRE_EQ(orders->log.size(), size_t(1));
        CHECK(orders->log[0].queued && orders->log[0].mines);
        Battlefield::cancel();
        select(mech);
        orders->log.clear();
        click(ground);
        click(ground, true);
        REQUIRE_EQ(orders->log.size(), size_t(2));
        CHECK(!orders->log[0].queued && !orders->log[0].run);
        CHECK(!orders->log[1].queued && orders->log[1].run);
        // Android can mark both of the next two taps as adjacent candidates after Inspect.
        // Only the two ordinary taps pair: the first must walk and the second may run.
        trigger("battle_info");
        click(ground);
        orders->log.clear();
        click(ground, true);
        click(ground, true);
        REQUIRE_EQ(orders->log.size(), size_t(2));
        CHECK(!orders->log[0].run && orders->log[1].run);
    }
}

TEST_CASE_ISOLATED("Native attack, guard and four support buttons") {
    start(1);
    auto iface = TacticalInterface();
    auto map = TacticalMap();
    auto orders = std::make_shared<Orders>();
    iface->SetOrderSink(orders);
    auto friendly = locate(MCMouseTarget::OwnMover);
    REQUIRE(friendly.x >= 0);
    click(friendly);
    REQUIRE(iface->AnySelected(true));
    auto ground = locate(MCMouseTarget::Nothing);
    REQUIRE(ground.x >= 0);

    constexpr const char* modes[] = {"battle_attack_from_position", "battle_attack_short_range",
        "battle_attack_medium_range", "battle_attack_long_range", "battle_guard"};
    for (size_t i = 0; i < std::size(modes); ++i) {
        auto button = map->ToolButtons[i].Lock();
        REQUIRE(button && !button->Disabled);
        trigger("battle_info");
        trigger(modes[i]);
        CHECK(!Battlefield::pending());
        CHECK(button->Pushed && iface->CurrentMode == button->Action && iface->OneShotMode);
        CHECK(selected(modes[i]));
        Battlefield::cancel(); // Hiding the overlay does not clear a native button.
        CHECK(selected(modes[i]));
        trigger(modes[i]);
        CHECK(!button->Pushed && iface->CurrentMode == MCInterfaceMode::None);
        CHECK(!selected(modes[i]));
        trigger(modes[i]);
        orders->log.clear();
        click(ground);
        REQUIRE_EQ(orders->log.size(), size_t(1));
        CHECK(orders->log[0].code == (i == 4 ? MCTacticalOrderCode::Guard : MCTacticalOrderCode::AttackPoint));
        CHECK(!orders->log[0].queued && iface->CurrentMode == MCInterfaceMode::None);
        MCTestGame::RunFrame(1.f/15);
        CHECK(!button->Pushed && !selected(modes[i]));
        const auto point = center(*button);
        MCScreenInput::RealClick(point.x, point.y);
        CHECK(selected(modes[i]) == button->Pushed);
        CHECK(button->Pushed);
        MCScreenInput::RealClick(point.x, point.y);
        CHECK(!selected(modes[i]));
    }
    // Hardware modes report the native button, including keys that intentionally do not latch it.
    constexpr SDL_Scancode modeKeys[] = {SDL_SCANCODE_C, SDL_SCANCODE_S, SDL_SCANCODE_M, SDL_SCANCODE_L, SDL_SCANCODE_G};
    for (size_t i = 0; i < std::size(modes); ++i) {
        auto point = center(*map->ToolButtons[i]);
        MCScreenInput::RealMove(ground.x, ground.y);
        MCScreenInput::RealKeyEvent(modeKeys[i], true, SDL_KMOD_NONE);
        CHECK(selected(modes[i]) == bool(map->ToolButtons[i]->Pushed && !map->ToolButtons[i]->Disabled));
        MCScreenInput::RealKeyEvent(modeKeys[i], false, SDL_KMOD_NONE);
        CHECK(selected(modes[i]) == bool(map->ToolButtons[i]->Pushed && !map->ToolButtons[i]->Disabled));
    }
    // PC parity: Guard can light up during a walk waypoint. The next click is still a queued move.
    trigger("battle_forced_order");
    trigger("battle_guard");
    CHECK(Battlefield::pending() == Battlefield::find("battle_forced_order"));
    CHECK(map->ToolButtons[4]->Pushed);
    orders->log.clear();
    click(friendly);
    REQUIRE_EQ(orders->log.size(), size_t(1));
    CHECK(orders->log[0].queued && orders->log[0].code == MCTacticalOrderCode::MoveToPoint);
    Battlefield::cancel();
    for (auto id : {"battle_attack_optimal_range", "battle_attack_conserving_ammo"}) {
        trigger(id);
        CHECK(selected(id) && !Battlefield::cancellableByChord());
        at(Begin, ground);
        dispatch(ChordBegin);
        dispatch(ChordTap);
        at(RightDown, ground);
        CHECK(MCInput::IsKeyDown(VK_RBUTTON));
        at(RightUp, ground);
        dispatch(End);
        CHECK(selected(id) && Battlefield::pending() == Battlefield::find(id));
        trigger(id); // Repeat cancels both E and O.
        CHECK(!selected(id) && !Battlefield::pending());
        trigger(id);
        click(ground);
        CHECK(!selected(id) && !Battlefield::pending());
        trigger(id);
        Battlefield::cancel();
        CHECK(!selected(id));
    }

    // Multiple UI commands can arrive between slow game frames. No predicted intermediate
    // selection may survive the authoritative snapshot at the next 5 Hz update.
    for (auto id : {"battle_info", "battle_select_multiple_units", "battle_attack_conserving_ammo"}) {
        for (int n = 0; n < 7; ++n) trigger(id);
        MCTestGame::RunFrame(.2f);
        CHECK(selected(id));
        for (int n = 0; n < 5; ++n) trigger(id);
        MCTestGame::RunFrame(.2f);
        CHECK(!selected(id) && !Battlefield::pending());
        CHECK(!MCInput::IsKeyDown(VK_SHIFT));
    }

    // Give the fixture one charge of each support. Mission one normally has only large artillery.
    auto commander = HomeCommander();
    commander->SetNumSmallStrikes(1);
    commander->SetNumLargeStrikes(1);
    commander->SetNumSensorStrikes(1);
    commander->SetNumCameraDrones(1);
    constexpr const char* support[] = {"battle_artillery1", "battle_artillery2", "battle_artillery3", "battle_artillery4"};
    auto rightClickWithTwoFingers = [&](MCPoint point) {
        at(Begin, point);
        dispatch(ChordBegin);
        at(RightDown, point);
        CHECK(MCInput::IsKeyDown(VK_RBUTTON));
        dispatch(ChordTap);
        at(RightUp, point);
        dispatch(End);
    };
    for (size_t i=0; i<std::size(support); ++i) {
        auto button = map->ArtilleryButtons[i].Lock();
        REQUIRE(button);
        button->Draw();
        REQUIRE(!button->Disabled);
        auto stock = [&] { return MCStrikesLeft(button->CommandId).value(); };

        // A held PC support key owns the same targeting state; key release removes it.
        iface->Keys = MCKeyBindings::Defaults();
        const auto key = static_cast<SDL_Scancode>(SDL_SCANCODE_1 + i);
        MCScreenInput::RealMove(ground.x, ground.y);
        MCScreenInput::RealKeyEvent(key, true, SDL_KMOD_NONE);
        CHECK(button->Armed && selected(support[i]));
        MCScreenInput::RealKeyEvent(key, false, SDL_KMOD_NONE);
        CHECK(!button->Armed && !selected(support[i]));
        // Native targeting takes ownership immediately, even with every keyboard binding removed.
        iface->Keys.fill(MCKeyBindings::NoKey);
        trigger(support[i]);
        REQUIRE(button->Armed && GuiSystem().Grabs(*button) && map->StatusLocked);
        CHECK(!button->KeyArmed && !Battlefield::pending() && stock() == 1);
        auto camera = MainHolder()->GetActivePane()->GetCamera();
        auto before = camera->Position;
        at(Begin, ground);
        dispatch(ChordBegin);
        dispatch(Scroll, 12, 8);
        dispatch(End);
        CHECK(camera->Position.X != before.X || camera->Position.Y != before.Y);
        CHECK(button->Armed && stock() == 1);
        CHECK(selected(support[i]));
        rightClickWithTwoFingers(ground);
        CHECK(button->Armed && GuiSystem().Grabs(*button) && !GamePaused && stock() == 1);
        Battlefield::cancel();
        CHECK(selected(support[i]) && button->Armed); // Overlay cleanup is not native support cancellation.
        trigger(support[i]);
        CHECK(!selected(support[i]) && !button->Armed);
        // Direct native panel input publishes exactly the same state.
        auto buttonPoint = center(*button);
        MCScreenInput::RealClick(buttonPoint.x, buttonPoint.y);
        CHECK(selected(support[i]) && button->Armed);
        MCScreenInput::RealClick(buttonPoint.x, buttonPoint.y);
        CHECK(!selected(support[i]) && !button->Armed);

        // As on PC, another click on the armed support button is a HUD target and spends nothing.
        trigger(support[i]);
        trigger(support[i]);
        CHECK(!button->Armed && !GuiSystem().GrabbedObject() && stock() == 1);

        // Choose a visible friendly position so Redux accepts the strike's line-of-sight check.
        friendly = locate(MCMouseTarget::OwnMover);
        REQUIRE(friendly.x >= 0);
        auto target = friendly;
        if (i % 2 == 1) {
            auto mover = std::static_pointer_cast<MCGameObject>(LockObject(iface->MouseObject));
            REQUIRE(mover);
            auto point = mover->GetPosition();
            map->SetDisplayType(MCTacmapPage::Map);
            map->WorldToTacMap(point, true);
            target = {map->GlobalX()+int(point.X), map->GlobalY()+int(point.Y)};
            REQUIRE(ScreenWindow()->FindObject(target.x, target.y) == map);
        }
        trigger(support[i]);
        REQUIRE(button->Armed);
        click(target);
        CHECK(!button->Armed && !GuiSystem().GrabbedObject() && !map->StatusLocked);
        REQUIRE_EQ(stock(), 0);
        CHECK(!selected(support[i]));
        button->Draw();
        REQUIRE(button->Disabled);
        trigger(support[i]);
        CHECK(!button->Armed && !GuiSystem().GrabbedObject() && stock() == 0 && !selected(support[i]));
    }
}

TEST_CASE_ISOLATED("Six attack modes share one exclusion group") {
    start(1);
    auto iface = TacticalInterface();
    auto map = TacticalMap();
    const auto friendly = locate(MCMouseTarget::OwnMover);
    REQUIRE(friendly.x >= 0);
    click(friendly);
    REQUIRE(iface->AnySelected(true));
    auto orders = std::make_shared<Orders>();
    iface->SetOrderSink(orders);
    constexpr const char* attacks[] = {
        "battle_attack_from_position", "battle_attack_short_range", "battle_attack_medium_range",
        "battle_attack_long_range", "battle_attack_conserving_ammo", "battle_attack_optimal_range"
    };
    auto checkOnly = [&](int chosen) {
        for (int i = 0; i < 6; ++i) CHECK(selected(attacks[i]) == (i == chosen));
        CHECK(!GamePaused && !GameAsked);
        CHECK(!MCInput::IsKeyDown(VK_ESCAPE));
    };
    for (auto preset : {&MCKeyBindings::Defaults(), &MCKeyBindings::Laptop()}) {
        iface->Keys = *preset;
        for (int from = 0; from < 6; ++from) for (int to = 0; to < 6; ++to) {
            // Old native modes can be chosen on the original panel, not just on the overlay.
            if (from < 4) {
                const auto point = center(*map->ToolButtons[from]);
                MCScreenInput::RealClick(point.x, point.y);
            } else trigger(attacks[from]);
            checkOnly(from);
            trigger(attacks[to]);
            checkOnly(from == to ? -1 : to);
            if (from != to) trigger(attacks[to]);
            checkOnly(-1);
        }
        // Tapping the native panel after E/O clears the old local selection before sending its click.
        for (int from : {4, 5}) for (int to = 0; to < 4; ++to) {
            trigger(attacks[from]);
            click(center(*map->ToolButtons[to]));
            CHECK(!Battlefield::pending());
            checkOnly(to);
            trigger(attacks[to]);
            checkOnly(-1);
        }
        CHECK(orders->log.empty()); // Switching must not create tactical orders.
        trigger("battle_forced_order");
        trigger(attacks[1]);
        trigger(attacks[3]);
        checkOnly(3);
        CHECK(Battlefield::pending() == Battlefield::find("battle_forced_order"));
        CHECK(iface->ForcingOrder);
        trigger(attacks[4]);
        checkOnly(4);
        CHECK(Battlefield::pending() == Battlefield::find(attacks[4]));
        CHECK(!iface->ForcingOrder);
        Battlefield::cancel();
        checkOnly(-1);
    }
    // The new group does not absorb movement modes or change their cleanup contract.
    trigger("battle_guard");
    trigger(attacks[4]);
    CHECK(selected("battle_guard") && selected(attacks[4]));
    Battlefield::cancel();
    CHECK(selected("battle_guard"));
    trigger("battle_guard");
}
