package main

import (
	"bufio"
	"os"
	"strings"
	"sync"
)

var (
	escaper   = strings.NewReplacer("\\", "\\\\", "\t", "\\t", "\n", "\\n", "\r", "\\r", "\x00", "")
	unescaper = strings.NewReplacer("\\\\", "\\", "\\t", "\t", "\\n", "\n", "\\r", "\r")
	output    = bufio.NewWriter(os.Stdout)
	outputMu  sync.Mutex
)

func emit(fields ...string) {
	outputMu.Lock()
	defer outputMu.Unlock()
	for i, field := range fields {
		if i > 0 {
			output.WriteByte('\t')
		}
		escaper.WriteString(output, field)
	}
	output.WriteByte('\n')
	output.Flush()
}

func parse(line string) []string {
	fields := strings.Split(strings.TrimRight(line, "\r\n"), "\t")
	for i := range fields {
		fields[i] = unescaper.Replace(fields[i])
	}
	return fields
}
