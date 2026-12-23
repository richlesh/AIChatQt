package com.glowingcat.aichat;

import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

/** Generates core/tests/data/rag/golden.json from the ORIGINAL Java KeywordIndex / DocumentRetriever. */
public class RagGolden {
    static String q(String s) {
        StringBuilder sb = new StringBuilder("\"");
        for (char c : s.toCharArray()) {
            switch (c) {
                case '\\' -> sb.append("\\\\");
                case '"' -> sb.append("\\\"");
                case '\n' -> sb.append("\\n");
                case '\r' -> sb.append("\\r");
                case '\t' -> sb.append("\\t");
                default -> { if (c < 0x20) sb.append(String.format("\\u%04x", (int) c)); else sb.append(c); }
            }
        }
        return sb.append('"').toString();
    }

    /** Must match gen() in test_documentretriever.cpp. */
    static String gen(int lines, int paraEvery) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < lines; i++) {
            sb.append("Line ").append(i).append(' ').append("x".repeat(i % 37 + 10)).append('\n');
            if (paraEvery > 0 && i % paraEvery == paraEvery - 1) sb.append('\n');
        }
        return sb.toString();
    }

    static Method m(Class<?> c, String name, Class<?>... types) throws Exception {
        Method mm = c.getDeclaredMethod(name, types);
        mm.setAccessible(true);
        return mm;
    }

    static String chunkJson(DocumentChunk c, boolean summary) {
        if (!summary) return "{\"source\":" + q(c.source()) + ",\"text\":" + q(c.text()) + "}";
        String t = c.text();
        return "{\"source\":" + q(c.source()) + ",\"len\":" + t.length() + ",\"head\":" + q(t.substring(0, Math.min(20, t.length())))
            + ",\"tail\":" + q(t.substring(Math.max(0, t.length() - 20))) + "}";
    }

    @SuppressWarnings("unchecked")
    public static void main(String[] args) throws Exception {
        Path out = Path.of(args[0]);
        DocumentRetriever dr = new DocumentRetriever(Path.of(System.getProperty("java.io.tmpdir")),
            List.of("/docs/doc-index.txt"), 5);
        List<DocumentChunk> chunks = (List<DocumentChunk>) m(DocumentRetriever.class, "loadAndChunkDocuments").invoke(dr);
        StringBuilder sb = new StringBuilder("{\n");
        sb.append("\"chunks\":[");
        for (int i = 0; i < chunks.size(); i++) sb.append(i > 0 ? ",\n" : "\n").append(chunkJson(chunks.get(i), false));
        sb.append("],\n");
        sb.append("\"strip\":").append(q(DocumentRetriever.loadAndStripDocuments(List.of("/docs/doc-index.txt")))).append(",\n");

        // chunkText cases
        Method chunkText = m(DocumentRetriever.class, "chunkText", String.class, String.class);
        int[][] cases = {{2000, 50}, {3000, 0}, {1800, 7}};
        sb.append("\"chunkText\":[");
        for (int k = 0; k < cases.length; k++) {
            List<DocumentChunk> r = (List<DocumentChunk>) chunkText.invoke(dr, "big.txt", gen(cases[k][0], cases[k][1]));
            sb.append(k > 0 ? ",\n" : "\n").append("{\"lines\":").append(cases[k][0]).append(",\"para\":").append(cases[k][1]).append(",\"chunks\":[");
            for (int i = 0; i < r.size(); i++) sb.append(i > 0 ? "," : "").append(chunkJson(r.get(i), true));
            sb.append("]}");
        }
        String noNl = "a".repeat(200000);
        List<DocumentChunk> r = (List<DocumentChunk>) chunkText.invoke(dr, "flat.txt", noNl);
        sb.append(",\n{\"flat\":200000,\"chunks\":[");
        for (int i = 0; i < r.size(); i++) sb.append(i > 0 ? "," : "").append(chunkJson(r.get(i), true));
        sb.append("]}],\n");

        // tokenizer
        Method tok = m(KeywordIndex.class, "tokenize", String.class);
        String[] toks = {"Hello, World! foo_bar #include <x.h> 3.14", "Caf\u00e9 na\u00efve \u00dcBER \u0130stanbul", "tab\tsep\nnl   spaces",
            "\u4e2d\u6587 \u0661\u0662 \u00b2 \u2160 \ud83d\ude00 emoji", "", "---"};
        sb.append("\"tokenize\":[");
        for (int i = 0; i < toks.length; i++) {
            List<String> t = (List<String>) tok.invoke(null, toks[i]);
            sb.append(i > 0 ? ",\n" : "\n").append("{\"in\":").append(q(toks[i])).append(",\"out\":[");
            for (int j = 0; j < t.size(); j++) sb.append(j > 0 ? "," : "").append(q(t.get(j)));
            sb.append("]}");
        }
        sb.append("],\n");

        // BM25 over the document chunks plus a synthetic corpus with ties
        KeywordIndex ki = new KeywordIndex(chunks);
        String[] queries = {"zebra", "zebra quokka", "frobnicator install", "sqrt power", "ADD R1 HALT", "nothing matches xyzzy",
            "the", "lib exports functions", "caf\u00e9", "python print", "zebra zebra zebra"};
        sb.append("\"queries\":[");
        for (int i = 0; i < queries.length; i++) {
            sb.append(i > 0 ? ",\n" : "\n").append("{\"q\":").append(q(queries[i])).append(",\"topK\":4,\"hits\":[");
            List<DocumentChunk> hits = ki.retrieve(queries[i], 4);
            for (int j = 0; j < hits.size(); j++) sb.append(j > 0 ? "," : "").append(chunks.indexOf(hits.get(j)));
            sb.append("]}");
        }
        sb.append("],\n");

        List<DocumentChunk> syn = new ArrayList<>();
        String[] texts = {"apple banana", "apple apple banana", "banana cherry", "apple", "cherry cherry cherry apple banana date",
            "date", "apple banana", "", "banana banana apple"};
        for (int i = 0; i < texts.length; i++) syn.add(new DocumentChunk("s" + i, texts[i]));
        KeywordIndex ks = new KeywordIndex(syn);
        String[] sq = {"apple", "banana", "apple banana", "cherry date", "date apple", "banana banana", "elderberry"};
        sb.append("\"synthetic\":{\"texts\":[");
        for (int i = 0; i < texts.length; i++) sb.append(i > 0 ? "," : "").append(q(texts[i]));
        sb.append("],\"queries\":[");
        for (int i = 0; i < sq.length; i++) {
            sb.append(i > 0 ? ",\n" : "\n").append("{\"q\":").append(q(sq[i])).append(",\"topK\":20,\"hits\":[");
            List<DocumentChunk> hits = ks.retrieve(sq[i], 20);
            for (int j = 0; j < hits.size(); j++) sb.append(j > 0 ? "," : "").append(hits.get(j).source().substring(1));
            sb.append("]}");
        }
        sb.append("]}\n}\n");
        Files.writeString(out, sb.toString(), StandardCharsets.UTF_8);
    }
}
