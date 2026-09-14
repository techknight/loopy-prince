// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Correct the near CALL/JMP targets Ghidra computes wrongly in real mode.
//
// Ghidra resolves a near rel16 target from the instruction's 16-bit
// offset relative to the image base segment (0x1000) and wraps it to 16
// bits, so a target whose linear address is 0x20000 or more comes out
// 64 KiB too low: the call from 1cc8:0f30 to 1cc8:88da resolved to
// 1000:555a, and the decompiler showed FUN_1000_56b2 for a call to
// 1cc8:8a32 wherever the wrong address happened to hold code. The
// encoding is unambiguous -- rel16 from the next instruction, within the
// caller's segment -- so this script recomputes every E8/E9 target from
// its bytes and its block's segment, deletes the wrong flow references,
// adds CALL_OVERRIDE_UNCONDITIONAL / JUMP_OVERRIDE_UNCONDITIONAL
// references (which the disassembler and decompiler honour over the
// computed flow), and disassembles the real targets. Run as a post
// script, then re-analyse and export (import.ps1 -Fix, then -Export).
//
//@category Prince
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.SegmentedAddress;
import ghidra.program.model.address.SegmentedAddressSpace;
import ghidra.program.model.listing.CodeUnit;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.RefType;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceManager;
import ghidra.program.model.symbol.SourceType;

public class FixNearCalls extends GhidraScript {
	@Override
	public void run() throws Exception {
		ReferenceManager rm = currentProgram.getReferenceManager();
		int fixed = 0, seen = 0, newCode = 0;
		java.util.List<Address> toDisassemble = new java.util.ArrayList<>();
		java.util.List<Address> toFunction = new java.util.ArrayList<>();
		for (MemoryBlock b : currentProgram.getMemory().getBlocks()) {
			if (!(b.getStart() instanceof SegmentedAddress))
				continue;
			SegmentedAddress start = (SegmentedAddress) b.getStart();
			int seg = start.getSegment();
			SegmentedAddressSpace space = (SegmentedAddressSpace) start.getAddressSpace();
			long segBase = (long) seg * 16;
			InstructionIterator it = currentProgram.getListing().getInstructions(b.getStart(), true);
			while (it.hasNext()) {
				Instruction ins = it.next();
				if (ins.getAddress().compareTo(b.getEnd()) > 0)
					break;
				byte[] bytes = ins.getBytes();
				if (bytes.length != 3 || (bytes[0] != (byte) 0xE8 && bytes[0] != (byte) 0xE9))
					continue;
				boolean isCall = bytes[0] == (byte) 0xE8;
				int rel = (bytes[1] & 0xFF) | ((bytes[2] & 0xFF) << 8);
				if (rel >= 0x8000)
					rel -= 0x10000;
				long flat = ins.getAddress().getOffset();
				long ip = flat - segBase;
				long targetOff = (ip + 3 + rel) & 0xFFFF;
				Address target = space.getAddress(seg, (int) targetOff);
				++seen;
				boolean ok = false;
				for (Address f : ins.getFlows()) {
					if (f.getOffset() == target.getOffset())
						ok = true;
				}
				if (ok)
					continue;
				for (Reference r : rm.getReferencesFrom(ins.getAddress())) {
					if (r.getReferenceType().isFlow() && r.getToAddress().getOffset() != target.getOffset())
						rm.delete(r);
				}
				rm.addMemoryReference(ins.getAddress(), target,
					isCall ? RefType.CALL_OVERRIDE_UNCONDITIONAL : RefType.JUMP_OVERRIDE_UNCONDITIONAL,
					SourceType.USER_DEFINED, CodeUnit.MNEMONIC);
				++fixed;
				toDisassemble.add(target);
				if (isCall)
					toFunction.add(target);
			}
		}
		for (Address a : toDisassemble) {
			if (currentProgram.getListing().getInstructionAt(a) == null) {
				disassemble(a);
				++newCode;
			}
		}
		for (Address a : toFunction) {
			if (getFunctionAt(a) == null && currentProgram.getListing().getInstructionAt(a) != null)
				createFunction(a, null);
		}
		println("FixNearCalls: " + seen + " near calls/jumps, " + fixed + " overridden, "
			+ newCode + " targets newly disassembled");
	}
}
