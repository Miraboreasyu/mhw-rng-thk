#include "thk_engine.h"
#include "thk_preset_io.h"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static thk::ThkVmContext MakeD0CtxSeg(std::int32_t nodeIdx,
                                      std::int32_t segStart,
                                      std::initializer_list<std::pair<std::int32_t, float>> targets,
                                      std::initializer_list<std::uint32_t> ctrls = {}) {
    thk::ThkVmContext lc{};
    lc.isValid    = true;
    lc.monsterPtr = 0x12340000ULL;
    lc.monsterId  = 101U;
    lc.depth      = 0U;
    lc.thkFileIdx = 0;
    lc.nodeArrIdx = nodeIdx;

    std::int32_t seg = segStart;
    for (auto [tn, w] : targets) {
        auto& c         = lc.cands[lc.candCount++];
        c.segIdx        = seg++;
        c.weight        = w;
        c.ctrlFlags     = thk::kCtrlElser;
        c.targetThkFile = 55;
        c.targetNodeId  = tn;
        lc.totalWeight += w;
    }
    for (std::uint32_t cf : ctrls) {
        auto& c         = lc.cands[lc.candCount++];
        c.segIdx        = seg++;
        c.weight        = 50.0f;
        c.ctrlFlags     = cf;
        c.targetThkFile = -1;
        c.targetNodeId  = -1;
        lc.totalWeight += 50.0f;
    }
    return lc;
}

static thk::ThkVmContext MakeD0Ctx(std::int32_t nodeIdx,
                                   std::initializer_list<std::pair<std::int32_t, float>> targets,
                                   std::initializer_list<std::uint32_t> ctrls = {}) {
    return MakeD0CtxSeg(nodeIdx, 1, targets, ctrls);
}

int main(int argc, char** argv) {
    const char* presetPath = (argc >= 2 && argv[1] && argv[1][0] != '\0') ? argv[1] : "presets/fatalis_sweet.txt";
    std::ifstream ifs(presetPath, std::ios::binary);
    assert(ifs.good());
    std::ostringstream oss;
    oss << ifs.rdbuf();

    thk::ThkPresetDocument doc{};
    std::string err;
    const bool parsed = thk::ParsePresetFromText(oss.str(), "fatalis_sweet", doc, err);
    if (!parsed) {
        std::fprintf(stderr, "ParsePresetFromText failed: %s\n", err.c_str());
        return 1;
    }
    std::printf("[OK] ParsePresetFromText(`%s`): %zu rules parsed cleanly\n", presetPath, doc.rules.size());

    thk::ThkEngine eng;
    eng.activePresetName = doc.name;
    eng.presetRules      = doc.rules;
    assert(eng.AnyActiveRuleNeedsNaturalMoves());

    // Synthetic unit test for prev=55:179 semantics
    thk::ThkEngine unit;
    thk::ThkRule prevRule{};
    prevRule.ruleId              = 1U;
    prevRule.condId              = 2001U;
    prevRule.filter.monsterId    = 101;
    prevRule.filter.depth        = 0;
    prevRule.filter.nodes[0]     = 77;
    prevRule.filter.nodeCount    = 1U;
    prevRule.filter.prevMoveFiles[0] = 55;
    prevRule.filter.prevMoveNodes[0] = 179;
    prevRule.filter.prevMoveCount    = 1U;
    prevRule.stepCount               = 1U;
    prevRule.steps[0].choiceCount    = 1U;
    prevRule.steps[0].choices[0].primary = thk::ThkBranchSpec::Target(55, 274);
    prevRule.steps[0].choices[0].weight  = 100.0f;

    thk::ThkRule stanceEndr{};
    stanceEndr.ruleId             = 2U;
    stanceEndr.condId             = 2002U;
    stanceEndr.filter.monsterId   = 101;
    stanceEndr.filter.depth       = 0;
    stanceEndr.filter.nodes[0]    = 14;
    stanceEndr.filter.nodeCount   = 1U;
    stanceEndr.stepCount          = 1U;
    stanceEndr.steps[0].choiceCount = 1U;
    stanceEndr.steps[0].choices[0].primary = thk::ThkBranchSpec::Ctrl(thk::kCtrlEndr);
    stanceEndr.steps[0].choices[0].weight  = 100.0f;

    unit.customRules.push_back(prevRule);
    unit.customRules.push_back(stanceEndr);
    assert(unit.AnyActiveRuleNeedsNaturalMoves());

    thk::ThkEvalDecision dec{};
    thk::ThkPendingWeightedPick wp{};
    bool needObs = false;
    std::uint32_t nv = 0U;

    const auto n77 = MakeD0Ctx(77, {{179, 50.0f}, {274, 50.0f}});
    const auto n14 = MakeD0Ctx(14, {}, {thk::kCtrlRandom, thk::kCtrlEndr});

    // 1. Before 55:179: prevRule must NOT match
    unit.EvaluateRulesLocked(n77, dec, wp, needObs, nv);
    assert(!dec.shouldOverride && needObs);

    // 2. Vanilla roll lands on 55:179 (cand 0) -> sets lastMove = 55:179 at n77.s1
    unit.RecordObservedVanillaLocked(n77, 0U, 0, nv);
    const auto* trk = unit.FindLatestTracker(101);
    assert(trk && trk->lastMove.valid && trk->lastMove.moveFile == 55 && trk->lastMove.moveNode == 179);
    assert(trk->lastMove.depth == 0U && trk->lastMove.file == 0 && trk->lastMove.node == 77 && trk->lastMove.seg0 == 1);

    // 3. Intervening control-only ENDR (n14) has file=-1 -> must NOT clobber lastMove or its origin context
    unit.EvaluateRulesLocked(n14, dec, wp, needObs, nv);
    assert(dec.shouldOverride);
    assert(trk->lastMove.moveFile == 55 && trk->lastMove.moveNode == 179);
    assert(trk->lastMove.node == 77 && trk->lastMove.seg0 == 1);

    // 4. Next n77 call MUST match prev=55:179 and force 55:274 (cand 1)
    unit.EvaluateRulesLocked(n77, dec, wp, needObs, nv);
    assert(dec.shouldOverride);
    assert(trk->lastMove.moveFile == 55 && trk->lastMove.moveNode == 274);
    assert(trk->ruleCntCount == 0U); // Stateless prev= consumes 0 ruleCounters slots

    // 5. Subsequent n77 call after 55:274 must NOT match prev=55:179
    unit.EvaluateRulesLocked(n77, dec, wp, needObs, nv);
    assert(!dec.shouldOverride);

    std::printf("[OK] prev=55:179 state machine & 0-counter-slot check PASSED!\n");

    // 6. Inline prev_node/prev_seg0 & named multi-slot ctx (`prev_ctx`) tests
    {
        const std::string ctxPreset =
            "name = prev_ctx_test\n"
            "ctx bi_far_tail mon=101 d=0 f=0 node=77 seg0=13..38\n"
            "ctx bi_far_tail mon=101 d=0 f=0 node=83 seg0=13\n"
            "rule mon=101 d=0 f=0 node=77 seg0=* -> 55:179 prev=55:175 prev_ctx=bi_far_tail\n"
            "rule mon=101 d=0 f=0 node=78 seg0=* -> 55:220 prev_ctx=bi_far_tail\n"
            "rule mon=101 d=0 f=0 node=75 seg0=* -> 55:297 prev=55:175 prev_node=75 prev_seg0=36\n";
        thk::ThkPresetDocument ctxDoc{};
        std::string ctxErr;
        assert(thk::ParsePresetFromText(ctxPreset, "prev_ctx_test", ctxDoc, ctxErr));
        assert(ctxDoc.contexts.size() == 1U && ctxDoc.contexts[0].slots.size() == 2U);
        assert(ctxDoc.rules.size() == 3U);

        thk::ThkEngine ce;
        ce.activePresetName = ctxDoc.name;
        ce.presetContexts   = ctxDoc.contexts;
        ce.presetRules      = ctxDoc.rules;
        assert(ce.AnyActiveRuleNeedsNaturalMoves());

        const auto p_n77_s13 = MakeD0CtxSeg(77, 13, {{175, 50.0f}, {179, 50.0f}, {220, 50.0f}});
        const auto p_n77_s50 = MakeD0CtxSeg(77, 50, {{175, 50.0f}, {179, 50.0f}, {220, 50.0f}});
        const auto p_n75_s36 = MakeD0CtxSeg(75, 36, {{175, 50.0f}, {297, 50.0f}});
        const auto p_n78_s1  = MakeD0CtxSeg(78, 1,  {{220, 50.0f}, {179, 50.0f}});

        // 55:175 from n75.s36 should NOT trigger n77 (requires bi_far_tail: n77.s13..38 or n83.s13),
        // and SHOULD trigger n75 (`prev_node=75 prev_seg0=36`).
        ce.RecordObservedVanillaLocked(p_n75_s36, 0U, 0, nv);
        ce.EvaluateRulesLocked(p_n77_s13, dec, wp, needObs, nv);
        assert(!dec.shouldOverride);
        ce.EvaluateRulesLocked(p_n75_s36, dec, wp, needObs, nv);
        assert(dec.shouldOverride && ce.recentControlled[0].targetNodeId == 297);

        // 55:175 from n77.s50 (wrong seg0) should NOT trigger bi_far_tail
        ce.RecordObservedVanillaLocked(p_n77_s50, 0U, 0, nv);
        ce.EvaluateRulesLocked(p_n77_s13, dec, wp, needObs, nv);
        assert(!dec.shouldOverride);

        // 55:175 from n77.s13 SHOULD trigger prev=55:175 prev_ctx=bi_far_tail -> 55:179
        ce.RecordObservedVanillaLocked(p_n77_s13, 0U, 0, nv);
        ce.EvaluateRulesLocked(p_n77_s13, dec, wp, needObs, nv);
        assert(dec.shouldOverride && ce.recentControlled[0].targetNodeId == 179);

        // Context-only `prev_ctx=bi_far_tail` (no `prev=`): 55:220 from n77.s13 matches slot 0 on n78 -> 55:220
        ce.RecordObservedVanillaLocked(p_n77_s13, 0U, 2, nv);
        ce.EvaluateRulesLocked(p_n78_s1, dec, wp, needObs, nv);
        assert(dec.shouldOverride && ce.recentControlled[0].targetNodeId == 220);

        const auto* ctrk = ce.FindLatestTracker(101);
        assert(ctrk && ctrk->ruleCntCount == 0U);

        // Undefined prev_ctx must fail cleanly
        thk::ThkPresetDocument badDoc{};
        std::string badErr;
        assert(!thk::ParsePresetFromText("rule mon=101 d=0 f=0 node=77 seg0=* -> 55:179 prev_ctx=missing\n",
                                         "bad", badDoc, badErr));
        assert(badErr.find("unknown prev_ctx") != std::string::npos);

        std::printf("[OK] Context-aware prev_node/prev_seg0/ctx/prev_ctx checks PASSED!\n");
    }

    // 7. Pure-C++ FIPS 180-4 SHA-256 test vectors & LoadPresetFromFile raw-text capture
    {
        assert(thk::Sha256HexLower(std::string("")) ==
               "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        assert(thk::Sha256HexLower(std::string("abc")) ==
               "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        assert(thk::Sha256HexLower(std::string("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
               "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
        // Verify exact 55-byte and 64-byte block padding boundaries
        assert(thk::Sha256HexLower(std::string(55U, 'a')) ==
               "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
        assert(thk::Sha256HexLower(std::string(64U, 'a')) ==
               "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");

        thk::ThkPresetDocument rawDoc{};
        std::string rawText, rawErr;
        assert(thk::LoadPresetFromFile(presetPath, "fatalis_sweet", rawDoc, rawErr, &rawText));
        assert(rawText == oss.str());
        assert(thk::Sha256HexLower(rawText).size() == 64U);
        std::printf("[OK] Pure-C++ SHA-256 vectors & LoadPresetFromFile raw text capture PASSED!\n");
    }

    // 8. Runtime THK register filter (`reg0..reg21`) parsing, edge cases & fatalis_p1_rv0_sequence replay
    {
        // Syntax edge cases & fail-closed checks
        {
            const std::string regSyntax =
                "name = reg_syntax_test\n"
                "rule mon=101 d=0 f=0 node=77 seg0=* -> 55:220 reg0=1\n"
                "rule mon=101 d=0 f=0 node=77 seg0=* -> 55:193 reg0=4..5\n"
                "rule mon=101 d=0 f=0 node=77 seg0=* -> 55:274 reg0=7+ reg11=0\n"
                "rule mon=101 d=0 f=0 node=77 seg0=* -> 55:179 var_0!=0 reg1=..3\n"
                "rule mon=101 d=0 f=0 node=78 seg0=* -> 55:179 reg21>=10\n";
            thk::ThkPresetDocument rdoc{};
            std::string rerr;
            assert(thk::ParsePresetFromText(regSyntax, "reg_syntax_test", rdoc, rerr));
            assert(rdoc.rules.size() == 5U);
            assert(rdoc.rules[0].filter.regCount == 1U && rdoc.rules[0].filter.regs[0].slot == 0U);
            assert(rdoc.rules[2].filter.regCount == 2U && rdoc.rules[2].filter.regs[1].slot == 11U);
            assert(rdoc.rules[3].filter.regs[0].negate && rdoc.rules[3].filter.regs[0].minVal == 0);
            assert(rdoc.rules[4].filter.regs[0].slot == 21U && rdoc.rules[4].filter.regs[0].hasMin &&
                   rdoc.rules[4].filter.regs[0].minVal == 10 && !rdoc.rules[4].filter.regs[0].hasMax);

            // Invalid register slot / syntax must fail cleanly
            thk::ThkPresetDocument badReg{};
            std::string badErr;
            assert(!thk::ParsePresetFromText("rule mon=101 d=0 f=0 node=77 seg0=* -> 55:179 reg22=1\n", "bad", badReg, badErr));
            assert(!thk::ParsePresetFromText("rule mon=101 d=0 f=0 node=77 seg0=* -> 55:179 reg0=5..3\n", "bad", badReg, badErr));
            assert(!thk::ParsePresetFromText("rule mon=101 d=0 f=0 node=77 seg0=* -> 55:179 reg0=abc\n", "bad", badReg, badErr));

            // Fail-closed when regsValid == false
            thk::ThkEngine re;
            re.activePresetName = rdoc.name;
            re.presetRules      = rdoc.rules;
            auto ctxNoRegs = MakeD0Ctx(77, {{220, 20.0f}, {193, 20.0f}, {274, 20.0f}, {179, 20.0f}});
            ctxNoRegs.regsValid = false;
            ctxNoRegs.regs[0]   = 1;
            re.EvaluateRulesLocked(ctxNoRegs, dec, wp, needObs, nv);
            assert(!dec.shouldOverride);

            // Exact, range, lower-bound + multi-slot, and !=0 matching
            auto ctxRegs = ctxNoRegs;
            ctxRegs.regsValid = true;
            ctxRegs.regs[0]   = 1;
            re.EvaluateRulesLocked(ctxRegs, dec, wp, needObs, nv);
            assert(dec.shouldOverride && re.recentControlled[0].targetNodeId == 220);
            assert(re.recentControlled[0].regsValid && re.recentControlled[0].reg0 == 1);

            ctxRegs.regs[0] = 5;
            re.EvaluateRulesLocked(ctxRegs, dec, wp, needObs, nv);
            assert(dec.shouldOverride && re.recentControlled[0].targetNodeId == 193);

            ctxRegs.regs[0] = 9;
            ctxRegs.regs[11] = 0;
            re.EvaluateRulesLocked(ctxRegs, dec, wp, needObs, nv);
            assert(dec.shouldOverride && re.recentControlled[0].targetNodeId == 274);

            // When reg11 != 0, rule 3 misses and rule 4 (`var_0!=0 reg1=..3`) matches!
            ctxRegs.regs[11] = 1;
            ctxRegs.regs[1]  = 3;
            re.EvaluateRulesLocked(ctxRegs, dec, wp, needObs, nv);
            assert(dec.shouldOverride && re.recentControlled[0].targetNodeId == 179);

            // When reg1 = 4, rule 4 also misses -> vanilla
            ctxRegs.regs[1] = 4;
            re.EvaluateRulesLocked(ctxRegs, dec, wp, needObs, nv);
            assert(!dec.shouldOverride);
        }

        // Full replay of compiled `presets/fatalis_p1_rv0_sequence.txt`
        std::ifstream rvIfs("presets/fatalis_p1_rv0_sequence.txt", std::ios::binary);
        assert(rvIfs.good());
        std::ostringstream rvOss;
        rvOss << rvIfs.rdbuf();
        thk::ThkPresetDocument rvDoc{};
        std::string rvErr;
        if (!thk::ParsePresetFromText(rvOss.str(), "fatalis_p1_rv0_sequence", rvDoc, rvErr)) {
            std::fprintf(stderr, "ParsePresetFromText(fatalis_p1_rv0_sequence) failed: %s\n", rvErr.c_str());
            return 1;
        }
        assert(rvDoc.rules.size() == 22U);

        thk::ThkEngine rve;
        rve.activePresetName = rvDoc.name;
        rve.presetRules      = rvDoc.rules;
        assert(!rve.AnyActiveRuleNeedsNaturalMoves()); // Pure stateless register filter

        auto mkFar  = [](std::int32_t rv0) {
            auto c = MakeD0Ctx(77, {{179, 23.0f}, {220, 17.0f}, {184, 25.0f}, {282, 10.0f}, {193, 20.0f}, {274, 5.0f}});
            c.regsValid = true;
            c.regs[0]   = rv0;
            return c;
        };
        auto mkNear = [](std::int32_t rv0) {
            auto c = MakeD0Ctx(75, {{172, 30.0f}, {298, 15.0f}, {185, 25.0f}, {297, 10.0f}, {274, 20.0f}});
            c.regsValid = true;
            c.regs[0]   = rv0;
            return c;
        };
        auto mkUltra = [](std::int32_t rv0) {
            auto c = MakeD0CtxSeg(79, 0, {{179, 35.0f}, {220, 30.0f}, {215, 35.0f}});
            c.regsValid = true;
            c.regs[0]   = rv0;
            return c;
        };

        // RV0 = 0 -> vanilla
        rve.EvaluateRulesLocked(mkFar(0), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && !wp.active);
        // RV0 = 1 -> >900 triple (55:220); <=900 vanilla
        rve.EvaluateRulesLocked(mkFar(1), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 220);
        rve.EvaluateRulesLocked(mkNear(1), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && !wp.active);
        // RV0 = 2 -> >900 single (55:179); <=900 vanilla
        rve.EvaluateRulesLocked(mkFar(2), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 179);
        rve.EvaluateRulesLocked(mkNear(2), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && !wp.active);
        // RV0 = 3 -> BOTH <=900 and >900 snake fire (55:274); >=4500 bans rush -> weighted 179/220
        rve.EvaluateRulesLocked(mkNear(3), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 274);
        rve.EvaluateRulesLocked(mkFar(3), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 274);
        rve.EvaluateRulesLocked(mkUltra(3), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && wp.active && wp.optCount == 2U);
        // RV0 = 4, 5 -> >900 cone (55:193); <=900 vanilla
        for (std::int32_t v : {4, 5}) {
            rve.EvaluateRulesLocked(mkFar(v), dec, wp, needObs, nv);
            assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 193);
            rve.EvaluateRulesLocked(mkNear(v), dec, wp, needObs, nv);
            assert(!dec.shouldOverride && !wp.active);
        }
        // RV0 = 6 -> >900 single (55:179); <=900 vanilla
        rve.EvaluateRulesLocked(mkFar(6), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 179);
        rve.EvaluateRulesLocked(mkNear(6), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && !wp.active);
        // RV0 = 7 -> <=900 near scratch (55:172); >900 cone (55:193)
        rve.EvaluateRulesLocked(mkNear(7), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 172);
        rve.EvaluateRulesLocked(mkFar(7), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 193);
        // RV0 = 8 -> >900 cone (55:193); <=900 vanilla
        rve.EvaluateRulesLocked(mkFar(8), dec, wp, needObs, nv);
        assert(dec.shouldOverride && rve.recentControlled[0].targetNodeId == 193);
        rve.EvaluateRulesLocked(mkNear(8), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && !wp.active);
        // RV0 = 9 -> n77/n75 vanilla; n79 bans rush (weighted 179/220)
        rve.EvaluateRulesLocked(mkFar(9), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && !wp.active);
        rve.EvaluateRulesLocked(mkUltra(9), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && wp.active && wp.optCount == 2U);
        // RV0 = 16 -> n79 vanilla
        rve.EvaluateRulesLocked(mkUltra(16), dec, wp, needObs, nv);
        assert(!dec.shouldOverride && !wp.active);
        // Stance check (n15.s14) -> ENDR (suppress 10% early switch)
        auto n15s14 = MakeD0CtxSeg(15, 14, {}, {thk::kCtrlRandom, thk::kCtrlEndr});
        n15s14.regsValid = true;
        n15s14.regs[0]   = 10;
        rve.EvaluateRulesLocked(n15s14, dec, wp, needObs, nv);
        assert(dec.shouldOverride && (rve.recentControlled[0].ctrlFlags & thk::kCtrlKindMask) == thk::kCtrlEndr);
        // Extra charge (n18.s7) at RV0=5 -> ENDR; at RV0=0 -> vanilla
        auto n18s7 = MakeD0CtxSeg(18, 7, {}, {thk::kCtrlRandom, thk::kCtrlEndr});
        n18s7.regsValid = true;
        n18s7.regs[0]   = 5;
        rve.EvaluateRulesLocked(n18s7, dec, wp, needObs, nv);
        assert(dec.shouldOverride && (rve.recentControlled[0].ctrlFlags & thk::kCtrlKindMask) == thk::kCtrlEndr);
        n18s7.regs[0] = 0;
        rve.EvaluateRulesLocked(n18s7, dec, wp, needObs, nv);
        assert(!dec.shouldOverride);

        const auto* rvTrk = rve.FindLatestTracker(101);
        assert(rvTrk && rvTrk->ruleCntCount == 0U);
        std::printf("[OK] Runtime reg0..21 filter & fatalis_p1_rv0_sequence replay PASSED!\n");
    }
    return 0;
}
