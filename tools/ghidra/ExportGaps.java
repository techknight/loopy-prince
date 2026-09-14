// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The coverage report: for every memory block, the ranges that are neither
// instructions nor defined data. A gap inside a code segment is code the
// analysis never reached (a handler installed through an interrupt vector,
// a routine only a far-pointer table names) or a table nobody has typed --
// either way, the unread-code queue that tools/cited.py adds to what the
// notes have not cited yet.
//
//   gaps.txt    BLOCK  SEG:OFF-SEG:OFF  bytes        gaps of 16 bytes or more
//               + a per-block summary at the end
//
//@category Prince
import java.io.File;
import java.io.PrintWriter;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.AddressRange;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.address.AddressSetView;
import ghidra.program.model.mem.MemoryBlock;

public class ExportGaps extends GhidraScript {
	@Override
	public void run() throws Exception {
		String[] args = getScriptArgs();
		File out = new File(args.length > 0 ? args[0] : "build/decomp");
		out.mkdirs();
		try (PrintWriter w = new PrintWriter(new File(out, "gaps.txt"))) {
			StringBuilder summary = new StringBuilder();
			for (MemoryBlock b : currentProgram.getMemory().getBlocks()) {
				AddressSet set = new AddressSet(b.getStart(), b.getEnd());
				AddressSetView undef = currentProgram.getListing()
					.getUndefinedRanges(set, false, monitor);
				long undefined = 0;
				int gaps = 0;
				for (AddressRange r : undef.getAddressRanges()) {
					undefined += r.getLength();
					if (r.getLength() >= 16) {
						w.printf("%-10s %s-%s %6d%n", b.getName(), r.getMinAddress(),
							r.getMaxAddress(), r.getLength());
						++gaps;
					}
				}
				summary.append(String.format("; %-10s %s-%s %7d bytes, %7d undefined, %d gaps >= 16%n",
					b.getName(), b.getStart(), b.getEnd(), b.getSize(), undefined, gaps));
			}
			w.print(summary);
		}
		println("ExportGaps: -> " + new File(out, "gaps.txt"));
	}
}
