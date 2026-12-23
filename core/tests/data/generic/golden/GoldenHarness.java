// Generates golden.json: what the Java GenericVendorConfig sends and returns for a set of cases.
// Run (from this directory), see README in the commit message / test_genericvendorconfig.cpp:
//   AIC=<AIChat>/src/main/java/com/glowingcat/aichat
//   javac -cp snakeyaml-2.2.jar -d out $AIC/GenericVendorConfig.java $AIC/ConfigPaths.java GoldenHarness.java
//   java -cp out:snakeyaml-2.2.jar com.glowingcat.aichat.GoldenHarness .. golden.json
package com.glowingcat.aichat;

import com.sun.net.httpserver.HttpServer;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

public class GoldenHarness {
    static final Set<String> KEEP = Set.of("content-type", "authorization", "accept", "x-api-key");

    record Resp(int status, String body) {}

    static class Case {
        String name, yaml, token = "tok-123", model = "m-1", op = "prompt";
        List<String[]> messages = new ArrayList<>();
        int repeat = 1;
        Map<String, Resp> responses = new LinkedHashMap<>();
        Case(String name, String yaml) { this.name = name; this.yaml = yaml; }
        Case msg(String r, String c) { messages.add(new String[]{r, c}); return this; }
        Case resp(String path, int status, String body) { responses.put(path, new Resp(status, body)); return this; }
        Case op(String o) { op = o; return this; }
        Case repeat(int n) { repeat = n; return this; }
    }

    static String esc(String s) {
        StringBuilder sb = new StringBuilder("\"");
        for (char c : s.toCharArray()) {
            switch (c) {
                case '"' -> sb.append("\\\"");
                case '\\' -> sb.append("\\\\");
                case '\n' -> sb.append("\\n");
                case '\r' -> sb.append("\\r");
                case '\t' -> sb.append("\\t");
                default -> { if (c < 0x20) sb.append(String.format("\\u%04x", (int) c)); else sb.append(c); }
            }
        }
        return sb.append('"').toString();
    }

    static String lastUser(List<String[]> ms) {
        for (int i = ms.size() - 1; i >= 0; i--) if ("user".equals(ms.get(i)[0])) return ms.get(i)[1];
        return "";
    }

    public static void main(String[] args) throws Exception {
        Path dataDir = Paths.get(args[0]);
        String sysMsg = "Be \"brief\"\nand kind";
        String nasty = "Line1\nLine2\t\"q\" \\ é 😀 \u0001 ${GUID} ${MODEL} ${AUTH_TOKEN}";
        List<Case> cases = new ArrayList<>();

        String chatReply = "{\"id\":\"x\",\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Hi \\\"there\\\"\\nline2 \\u00e9 \\u0041 \\/ \\q \\ud83d\\ude00\"}}]}";
        cases.add(new Case("multi-turn", "multi.yml").msg("system", sysMsg).msg("user", "hi").msg("assistant", "yo").msg("user", nasty)
                .resp("/v1/chat/completions", 200, chatReply));
        cases.add(new Case("multi-turn-no-system", "multi.yml").msg("user", "hello").resp("/v1/chat/completions", 200, chatReply));
        cases.add(new Case("single-shot", "single.yml").msg("system", sysMsg).msg("user", "hi").msg("assistant", "yo").msg("user", nasty)
                .resp("/api/conversation", 200, chatReply));
        cases.add(new Case("single-shot-no-system", "single.yml").msg("user", "hi").resp("/api/conversation", 200, chatReply));
        cases.add(new Case("messages-no-system", "nosys.yml").msg("system", sysMsg).msg("user", "hi").msg("assistant", "yo").msg("user", nasty)
                .resp("/v1/messages", 200, "{\"content\":[{\"type\":\"text\",\"text\":\"ok\"}]}"));
        cases.add(new Case("http-500", "multi.yml").msg("user", "hi").resp("/v1/chat/completions", 500, "boom"));
        cases.add(new Case("http-500-long", "multi.yml").msg("user", "hi").resp("/v1/chat/completions", 500, "é".repeat(400)));
        cases.add(new Case("no-content-path-result", "multi.yml").msg("user", "hi").resp("/v1/chat/completions", 200, "{\"x\":1}"));
        cases.add(new Case("whole-body", "nopath.yml").msg("user", "a\"b").resp("/raw", 200, " {\"whole\": true}\n"));
        cases.add(new Case("no-response-section", "noresp.yml").msg("user", "hi").resp("/raw", 200, "x"));
        cases.add(new Case("no-prompt-section", "noprompt.yml").msg("user", "hi"));

        String tok = "{\"access_token\":\"AT-1\",\"expires_in\":3600,\"x\":{\"access_token\":\"nested\"}}";
        cases.add(new Case("auth-cached", "auth.yml").msg("user", "hi").repeat(2)
                .resp("/identity/token", 200, tok).resp("/ml/v1/text/chat", 200, chatReply));
        cases.add(new Case("auth-expiry-zero", "auth.yml").msg("user", "hi").repeat(2)
                .resp("/identity/token", 200, "{\"access_token\":\"AT-2\",\"expires_in\":0}").resp("/ml/v1/text/chat", 200, chatReply));
        cases.add(new Case("auth-expiry-epoch", "auth.yml").msg("user", "hi").repeat(2)
                .resp("/identity/token", 200, "{\"access_token\":\"AT-3\",\"expires_in\":4102444800}").resp("/ml/v1/text/chat", 200, chatReply));
        cases.add(new Case("auth-expiry-bad", "auth.yml").msg("user", "hi").repeat(2)
                .resp("/identity/token", 200, "{\"access_token\":\"AT-4\",\"expires_in\":\"soon\"}").resp("/ml/v1/text/chat", 200, chatReply));
        cases.add(new Case("auth-no-expiry-path", "auth_noexp.yml").msg("user", "hi").repeat(2)
                .resp("/identity/token", 200, "{\"token\":\"T9\"}").resp("/chat", 200, "{\"r\":\"fine\"}"));
        cases.add(new Case("auth-http-401", "auth.yml").msg("user", "hi")
                .resp("/identity/token", 401, "{\"errorMessage\":\"" + "bad key ".repeat(40) + "\"}"));
        cases.add(new Case("auth-no-token", "auth.yml").msg("user", "hi").resp("/identity/token", 200, "{\"nope\":1}"));
        cases.add(new Case("auth-no-response-config", "auth_noresp.yml").msg("user", "hi").resp("/identity/token", 200, "{}"));

        cases.add(new Case("models-multi", "multi.yml").op("models")
                .resp("/v1/models", 200, "{\"object\":\"list\",\"data\":[{\"id\":\"gpt-a\",\"object\":\"model\"},{\"id\" : \"gpt-b\"},{\"nid\":\"zz\"},{\"id\":\"gpt-c\"}]}"));
        cases.add(new Case("models-http-error", "multi.yml").op("models").resp("/v1/models", 403, "no"));
        cases.add(new Case("models-whole-array", "single.yml").op("models")
                .resp("/api/models", 200, "\n [{\"model_id\":\"a/b\",\"short_description\":\"d\"},{\"model_id\":\"c\"}] \n"));
        cases.add(new Case("models-not-array", "single.yml").op("models").resp("/api/models", 200, "{\"model_id\":\"a\"}"));
        cases.add(new Case("models-post-auth", "auth.yml").op("models").repeat(1)
                .resp("/identity/token", 200, tok)
                .resp("/ml/v1/models", 200, "{\"resources\":[{\"model_id\":\"ibm/granite\"},{\"model_id\":\"meta/llama\"}]}"));
        cases.add(new Case("models-none-configured", "nosys.yml").op("models"));

        // ContentPath evaluator
        String[][] paths = {
            {"{\"choices\":[{\"message\":{\"content\":\"A\"}},{\"message\":{\"content\":\"B\"}}]}", "choices[1].message.content"},
            {"{\"choices\":[{\"message\":{\"content\":\"A\"}}]}", "choices[5].message.content"},
            {"{\"choices\":[]}", "choices[0]"},
            {"{\"choices\":[{\"a\":1},{\"b\":[1,2,{\"c\":\"deep\"}]}]}", "choices[1].b[2].c"},
            {"{\"a\":{\"b\":{\"c\":42}}}", "a.b.c"},
            {"{\"a\":true,\"b\":null}", "b"},
            {"{\"a\":true,\"b\":null}", "a"},
            {"{\"a\":[1,2,3]}", "a"},
            {"{\"a\":{\"k\":\"v\"}}", "a"},
            {"{\"a\":\"x\"}", "missing"},
            {"{\"a\":\"x\"}", "a.b"},
            {"{\"a\":\"x\"}", "a[0]"},
            {"[1,[2,3],\"s\"]", "[1][0]"},
            {"[1,[2,3],\"s\"]", "[2]"},
            {"  {\"a\" :   \"spaced\"  }  ", "a"},
            {"{\"o\":{\"a\":1},\"a\":2}", "a"},
            {"{\"o\":[{\"a\":1}],\"a\":3}", "a"},
            {"{\"s\":\"has \\\"a\\\": 1 inside\",\"a\":4}", "a"},
            {"{\"s\":\"{\\\"a\\\":9}\"}", "s"},
            {"{\"a\":\"\\u00e9\\u4e2d\\n\\t\\r\\\\ \\/ \\b \\f \\x\"}", "a"},
            {"{\"a\":\"short\\u00\"}", "a"},
            {"{\"a\":\"\"}", "a"},
            {"{\"a\":1.5e3,\"b\":-2}", "a"},
            {"{\"a\":1.5e3,\"b\":-2}", "b"},
            {"{\"a\":{\"b\":1}}", ""},
            {"{\"a\":\"x\"}", "a."},
            {"{\"a-b\":\"dash\",\"c d\":\"space\"}", "a-b"},
            {"{\"a\":\"x\"}", ".a"},
            {"plain text", "a"},
            {"{\"a\":\"unterminated", "a"},
            {"{\"a\":[1,2", "a"},
            {"{\"a\":[1,2", "a[1]"},
        };
        for (int i = 0; i < paths.length; i++) {
            Case c = new Case("path-" + i, "path.yml").msg("user", "q").resp("/p", 200, paths[i][0]);
            c.yaml = "path.yml\u0000" + paths[i][1];
            cases.add(c);
        }

        HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        int port = server.getAddress().getPort();
        final List<String> seen = new ArrayList<>();
        final Map<String, Resp>[] current = new Map[1];
        server.createContext("/", ex -> {
            byte[] reqBody = ex.getRequestBody().readAllBytes();
            StringBuilder h = new StringBuilder("{");
            boolean first = true;
            for (String k : new TreeSet<>(ex.getRequestHeaders().keySet())) {
                if (!KEEP.contains(k.toLowerCase())) continue;
                if (!first) h.append(",");
                first = false;
                h.append(esc(k.toLowerCase())).append(":").append(esc(ex.getRequestHeaders().getFirst(k)));
            }
            h.append("}");
            String target = ex.getRequestURI().getRawPath() + (ex.getRequestURI().getRawQuery() != null ? "?" + ex.getRequestURI().getRawQuery() : "");
            seen.add("{\"method\":" + esc(ex.getRequestMethod()) + ",\"target\":" + esc(target) + ",\"headers\":" + h
                    + ",\"body\":" + esc(new String(reqBody, StandardCharsets.UTF_8)) + "}");
            Resp r = current[0].get(ex.getRequestURI().getPath());
            if (r == null) r = new Resp(404, "no route");
            byte[] out = r.body().getBytes(StandardCharsets.UTF_8);
            ex.sendResponseHeaders(r.status(), out.length);
            ex.getResponseBody().write(out);
            ex.close();
        });
        server.start();

        StringBuilder json = new StringBuilder("[\n");
        boolean firstCase = true;
        for (Case c : cases) {
            String yamlName = c.yaml, pathArg = null;
            if (yamlName.contains("\u0000")) { String[] p = yamlName.split("\u0000", 2); yamlName = p[0]; pathArg = p[1]; }
            String yamlText = Files.readString(dataDir.resolve(yamlName), StandardCharsets.UTF_8);
            if (pathArg != null) yamlText = yamlText.replace("@PATH@", pathArg);

            Path home = Files.createTempDirectory("goldenhome");
            System.setProperty("user.home", home.toString());
            Path cfgDir = home.resolve(".config/glowingcat");
            Files.createDirectories(cfgDir);
            Files.writeString(cfgDir.resolve("generic.yml"), yamlText.replace("@BASE@", "http://127.0.0.1:" + port), StandardCharsets.UTF_8);

            seen.clear();
            current[0] = c.responses;
            GenericVendorConfig cfg = new GenericVendorConfig();
            List<Map<String, String>> msgs = new ArrayList<>();
            for (String[] m : c.messages) msgs.add(Map.of("role", m[0], "content", m[1]));
            String prompt = lastUser(c.messages);
            List<String> results = new ArrayList<>();
            for (int i = 0; i < c.repeat; i++) {
                String res;
                try {
                    if (c.op.equals("models")) {
                        List<String> ms = cfg.fetchModels(c.token);
                        StringBuilder a = new StringBuilder("[");
                        for (int k = 0; k < ms.size(); k++) { if (k > 0) a.append(","); a.append(esc(ms.get(k))); }
                        res = "{\"models\":" + a + "]}";
                    } else if (!cfg.isValid()) {
                        res = "{\"error\":" + esc("Generic vendor not configured. Use Configure... in Preferences.") + "}";
                    } else {
                        String r = cfg.callPrompt(c.token, c.model, prompt, msgs);
                        res = r == null ? "{\"null\":true}" : "{\"result\":" + esc(r) + "}";
                    }
                } catch (Exception e) {
                    res = "{\"error\":" + esc(String.valueOf(e.getMessage())) + "}";
                }
                results.add(res);
            }
            String guid = cfg.getGuid();
            if (!firstCase) json.append(",\n");
            firstCase = false;
            json.append("{\"name\":").append(esc(c.name)).append(",\"yaml\":").append(esc(yamlText))
                .append(",\"op\":").append(esc(c.op)).append(",\"token\":").append(esc(c.token)).append(",\"model\":").append(esc(c.model))
                .append(",\"repeat\":").append(c.repeat)
                .append(",\"messages\":[");
            for (int k = 0; k < c.messages.size(); k++) {
                if (k > 0) json.append(",");
                json.append("[").append(esc(c.messages.get(k)[0])).append(",").append(esc(c.messages.get(k)[1])).append("]");
            }
            json.append("],\"responses\":{");
            boolean fr = true;
            for (var e : c.responses.entrySet()) {
                if (!fr) json.append(",");
                fr = false;
                json.append(esc(e.getKey())).append(":{\"status\":").append(e.getValue().status()).append(",\"body\":").append(esc(e.getValue().body())).append("}");
            }
            json.append("},\"guid\":").append(esc(guid)).append(",\"results\":[").append(String.join(",", results)).append("],\"requests\":[")
                .append(String.join(",", seen)).append("]}");
        }
        json.append("\n]\n");
        server.stop(0);
        Files.writeString(Paths.get(args[1]), json.toString(), StandardCharsets.UTF_8);
        System.out.println("wrote " + cases.size() + " cases");
    }
}
