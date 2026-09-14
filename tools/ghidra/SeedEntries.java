// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Seed the analysis with the entry points the notes know, and mark the
// data segment volatile.
//
// The MZ loader sets the entry point from the header, so the first import
// already finds the C runtime and most of what it calls; what it misses are
// the routines only ever reached through interrupt vectors and through
// tables of far pointers (the timer and keyboard handlers, the sequence
// interpreter's dispatch), which the notes add here as they are found.
// The file is tools/x86_entries.txt:
//   SEG:OFF [name]          an entry point (# comments)
//   !data SEG:OFF           the data segment starts here: split the block
//                           and mark everything from there volatile
//
// Volatile matters: the frame loop spins on a counter the timer interrupt
// advances. Without it the decompiler folds `x = 0; while (x == 0);` into
// an endless loop and prunes everything after it as unreachable.
//
//@category Prince
import java.io.BufferedReader;
import java.io.FileReader;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

public class SeedEntries extends GhidraScript {
	@Override
	public void run() throws Exception {
		String[] args = getScriptArgs();
		String arg = args.length > 0 ? String.join(";", args) : "tools/x86_entries.txt";
		int n = 0;
		setSegmentContexts();
		// Several files, as separate arguments or ';'-separated (the .bat
		// launcher splits on ';'): the hand-written entries and the
		// near-call targets tools/x86_seed.py found missing. A file that
		// does not exist yet is skipped.
		for (String path : arg.split(";")) {
			if (!new java.io.File(path).isFile()) {
				println("SeedEntries: no " + path + " (skipped)");
				continue;
			}
			n += seed(path);
		}
		println("SeedEntries: " + n + " entries");
	}

	private int seed(String path) throws Exception {
		int n = 0;
		try (BufferedReader br = new BufferedReader(new FileReader(path))) {
			String line;
			while ((line = br.readLine()) != null) {
				line = line.replaceAll("#.*", "").trim();
				if (line.isEmpty())
					continue;
				String[] parts = line.split("\\s+");
				if (parts[0].equals("!data")) {
					markData(parts[1]);
					continue;
				}
				Address a = toAddr(parts[0]);
				if (a == null) {
					println("SeedEntries: bad address " + parts[0]);
					continue;
				}
				disassemble(a);
				Function f = getFunctionAt(a);
				if (f == null)
					f = createFunction(a, parts.length > 1 ? parts[1] : null);
				if (f != null && parts.length > 1)
					f.setName(parts[1], SourceType.USER_DEFINED);
				++n;
			}
		}
		return n;
	}

	//
	// The CS context per block.
	//
	// Real-mode near calls and jumps are resolved against the CS value the
	// analysis carries as a context register, and the MZ loader leaves it at
	// the image base (0x1000) for every block. A block whose own segment is
	// 0x1CC8 then has every near target computed relative to 0x1000 and
	// wrapped to 16 bits: a call from 1cc8:0f30 to 1cc8:88da resolved to
	// 1000:555a, 64 KiB too low, and the decompiler showed a wrong callee
	// wherever that wrong address happened to hold code (FUN_1000_56b2 for
	// the DAT loader 1cc8:8a32). Setting CS to each block's segment makes
	// the arithmetic right for the whole block, since no block is longer
	// than 64 KiB.
	//
	private void setSegmentContexts() throws Exception {
		ghidra.program.model.listing.ProgramContext ctx = currentProgram.getProgramContext();
		ghidra.program.model.lang.Register cs = ctx.getRegister("CS");
		if (cs == null) {
			println("SeedEntries: no CS register in this language");
			return;
		}
		for (MemoryBlock b : currentProgram.getMemory().getBlocks()) {
			if (!(b.getStart() instanceof ghidra.program.model.address.SegmentedAddress))
				continue;
			int seg = ((ghidra.program.model.address.SegmentedAddress) b.getStart()).getSegment();
			ctx.setValue(cs, b.getStart(), b.getEnd(), java.math.BigInteger.valueOf(seg));
			println(String.format("SeedEntries: CS=%04X over %s (%s..%s)", seg, b.getName(), b.getStart(), b.getEnd()));
		}
	}

	private void markData(String where) throws Exception {
		Address a = toAddr(where);
		MemoryBlock b = currentProgram.getMemory().getBlock(a);
		if (b == null) {
			println("SeedEntries: !data " + where + " is in no block");
			return;
		}
		if (!b.getStart().equals(a)) {
			currentProgram.getMemory().split(b, a);
			b = currentProgram.getMemory().getBlock(a);
		}
		b.setName("dgroup");
		b.setVolatile(true);
		// Everything after it too (the loader may have made several blocks).
		for (MemoryBlock other : currentProgram.getMemory().getBlocks()) {
			if (other.getStart().compareTo(a) > 0 && other.getStart().getAddressSpace().equals(a.getAddressSpace()))
				other.setVolatile(true);
		}
		println("SeedEntries: data from " + where + " marked volatile");
	}
}
