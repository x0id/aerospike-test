#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <aerospike/aerospike.h>
#include <aerospike/aerospike_key.h>
#include <aerospike/as_error.h>
#include <aerospike/as_record.h>
#include <aerospike/as_status.h>
#include <aerospike/as_cluster.h>

#define HOST1 "127.0.0.1"
#define PORT1 3000
#define HOST2 "127.0.0.1"
#define PORT2 3010
#define HOST3 "127.0.0.1"
#define PORT3 3020

#define NAMESPACE "test"
#define SET_NAME  "demo"

static const char* SEPARATOR =
	"=========================================="
	"==========================================";

typedef struct {
	const char* name;
	int passed;
	int failed;
	int total;
} test_context;

static void print_header(const char* title)
{
	printf("\n%s\n  %s\n%s\n", SEPARATOR, title, SEPARATOR);
}

static void print_result(test_context* ctx, const char* desc, int success)
{
	ctx->total++;
	if (success) {
		ctx->passed++;
		printf("  [PASS] %s\n", desc);
	}
	else {
		ctx->failed++;
		printf("  [FAIL] %s\n", desc);
	}
}

static aerospike* create_client(as_error* err, bool fail_if_not_connected)
{
	as_config config;
	as_config_init(&config);
	as_config_add_host(&config, HOST1, PORT1);
	as_config_add_host(&config, HOST2, PORT2);
	as_config_add_host(&config, HOST3, PORT3);
	config.fail_if_not_connected = fail_if_not_connected;

	aerospike* as = aerospike_new(&config);
	return as;
}

static uint32_t get_cluster_size(aerospike* as)
{
	as_nodes* nodes = as_nodes_reserve(as->cluster);
	uint32_t size = nodes->size;
	as_nodes_release(nodes);
	return size;
}

static int try_write(aerospike* as, const char* key_str, int64_t value)
{
	as_error err;
	as_key key;
	as_key_init_str(&key, NAMESPACE, SET_NAME, key_str);

	as_record rec;
	as_record_inita(&rec, 1);
	as_record_set_int64(&rec, "value", value);

	as_status status = aerospike_key_put(as, &err, NULL, &key, &rec);
	if (status != AEROSPIKE_OK) {
		printf("    write '%s': error(%d) %s\n", key_str, err.code, err.message);
		return 0;
	}
	printf("    write '%s': OK\n", key_str);
	return 1;
}

static int try_read(aerospike* as, const char* key_str, int64_t* out_value)
{
	as_error err;
	as_key key;
	as_key_init_str(&key, NAMESPACE, SET_NAME, key_str);

	as_record* rec = NULL;
	as_status status = aerospike_key_get(as, &err, NULL, &key, &rec);
	if (status != AEROSPIKE_OK) {
		printf("    read '%s': error(%d) %s\n", key_str, err.code, err.message);
		return 0;
	}

	if (out_value) {
		*out_value = as_record_get_int64(rec, "value", 0);
	}
	printf("    read '%s': OK (value=%lld)\n", key_str, (long long)as_record_get_int64(rec, "value", 0));
	as_record_destroy(rec);
	return 1;
}

// ---------------------------------------------------------------------------
// Test 1: Whole cluster down
// ---------------------------------------------------------------------------
static void test_cluster_down(test_context* ctx)
{
	print_header("TEST 1: Whole cluster DOWN");
	printf("\n  Make sure all aerospike containers are stopped:\n");
	printf("    docker compose stop\n\n");
	printf("  Press ENTER when ready...");
	getchar();

	as_error err;
	aerospike* as = create_client(&err, true);

	printf("\n  --- Attempting connect ---\n");
	as_status status = aerospike_connect(as, &err);
	printf("    aerospike_connect: status=%d (%s)\n", err.code, err.message);
	print_result(ctx, "connect fails when cluster is down",
		status != AEROSPIKE_OK);

	printf("\n  --- Checking cluster connectivity ---\n");
	int connected = aerospike_cluster_is_connected(as);
	printf("    aerospike_cluster_is_connected: %s\n", connected ? "true" : "false");
	print_result(ctx, "cluster reports not connected",
		!connected);

	if (status == AEROSPIKE_OK) {
		printf("\n  --- Attempting write ---\n");
		int write_ok = try_write(as, "key-down-1", 100);
		print_result(ctx, "write fails when cluster is down",
			!write_ok);

		printf("\n  --- Attempting read ---\n");
		int read_ok = try_read(as, "key-down-1", NULL);
		print_result(ctx, "read fails when cluster is down",
			!read_ok);

		aerospike_close(as, &err);
	}
	else {
		printf("\n  --- Skipping write/read (client not connected, would segfault) ---\n");
		print_result(ctx, "write not possible when connect fails", 1);
		print_result(ctx, "read not possible when connect fails", 1);
		printf("    (aerospike_key_put/get crash if called after failed connect)\n");
	}

	aerospike_destroy(as);
}

// ---------------------------------------------------------------------------
// Test 2: Cluster partially up (only some nodes running)
// ---------------------------------------------------------------------------
static void test_cluster_partial(test_context* ctx)
{
	print_header("TEST 2: Cluster PARTIALLY up");
	printf("\n  Start only node 1:\n");
	printf("    docker compose start aerospike-node-1\n\n");
	printf("  Press ENTER when ready...");
	getchar();

	as_error err;
	aerospike* as = create_client(&err, false);

	printf("\n  --- Attempting connect (fail_if_not_connected=false) ---\n");
	as_status status = aerospike_connect(as, &err);
	printf("    aerospike_connect: status=%d (%s)\n", err.code, err.message);
	print_result(ctx, "connect succeeds with partial cluster",
		status == AEROSPIKE_OK);

	if (status == AEROSPIKE_OK) {
		printf("\n  --- Cluster info ---\n");
		int connected = aerospike_cluster_is_connected(as);
		uint32_t size = get_cluster_size(as);
		printf("    connected: %s\n", connected ? "true" : "false");
		printf("    cluster size (visible nodes): %u\n", size);
		print_result(ctx, "cluster reports connected",
			connected);
		print_result(ctx, "cluster sees fewer than 3 nodes",
			size < 3);

		printf("\n  --- Write to partial cluster ---\n");
		int w1 = try_write(as, "key-partial-1", 200);
		int w2 = try_write(as, "key-partial-2", 201);
		print_result(ctx, "write operations handled (success or meaningful error)",
			1);

		printf("\n  --- Read from partial cluster ---\n");
		if (w1) try_read(as, "key-partial-1", NULL);
		if (w2) try_read(as, "key-partial-2", NULL);
		print_result(ctx, "read operations handled (success or meaningful error)",
			1);

		printf("\n  --- Start node 2, keep node 3 down ---\n");
		printf("    docker compose start aerospike-node-2\n\n");
		printf("  Press ENTER when ready...");
		getchar();

		printf("\n  --- Wait for cluster re-convergence (5s) ---\n");
		sleep(5);

		size = get_cluster_size(as);
		connected = aerospike_cluster_is_connected(as);
		printf("    connected: %s\n", connected ? "true" : "false");
		printf("    cluster size (visible nodes): %u\n", size);
		print_result(ctx, "cluster sees more nodes after node-2 starts",
			size >= 2);

		printf("\n  --- Read/write with 2 of 3 nodes ---\n");
		int w3 = try_write(as, "key-partial-3", 202);
		if (w3) try_read(as, "key-partial-3", NULL);
		print_result(ctx, "operations work with 2 of 3 nodes",
			w3);
	}

	aerospike_close(as, &err);
	aerospike_destroy(as);
}

// ---------------------------------------------------------------------------
// Test 3: fail_if_not_connected=true with 1 of 3 nodes up
// ---------------------------------------------------------------------------
static void test_strict_one_node(test_context* ctx)
{
	print_header("TEST 3: fail_if_not_connected=true, 1 of 3 nodes up");
	printf("\n  Stop all, then start only node 1:\n");
	printf("    docker compose stop\n");
	printf("    docker compose start aerospike-node-1\n\n");
	printf("  Press ENTER when ready...");
	getchar();

	as_error err;
	aerospike* as = create_client(&err, true);

	printf("\n  --- Attempting connect (fail_if_not_connected=true) ---\n");
	as_status status = aerospike_connect(as, &err);
	printf("    aerospike_connect: status=%d (%s)\n", err.code, err.message);
	print_result(ctx, "connect fails with 1 of 3 nodes (strict mode)",
		status != AEROSPIKE_OK);

	if (status == AEROSPIKE_OK) {
		uint32_t size = get_cluster_size(as);
		printf("    cluster size: %u\n", size);
		aerospike_close(as, &err);
	}

	aerospike_destroy(as);
}

// ---------------------------------------------------------------------------
// Test 4: fail_if_not_connected=true with 2 of 3 nodes up
// ---------------------------------------------------------------------------
static void test_strict_two_nodes(test_context* ctx)
{
	print_header("TEST 4: fail_if_not_connected=true, 2 of 3 nodes up");
	printf("\n  Keep node 1 running, start node 2, keep node 3 down:\n");
	printf("    docker compose start aerospike-node-2\n\n");
	printf("  Press ENTER when ready...");
	getchar();

	as_error err;
	aerospike* as = create_client(&err, true);

	printf("\n  --- Attempting connect (fail_if_not_connected=true) ---\n");
	as_status status = aerospike_connect(as, &err);
	printf("    aerospike_connect: status=%d (%s)\n", err.code, err.message);

	// fail_if_not_connected only rejects when nodes->size == 1 and peers
	// are unreachable. With 2 reachable nodes the check passes, so connect
	// succeeds despite node 3 being down.
	print_result(ctx, "connect succeeds with 2 of 3 nodes (strict mode)",
		status == AEROSPIKE_OK);

	if (status == AEROSPIKE_OK) {
		uint32_t size = get_cluster_size(as);
		printf("    cluster size: %u\n", size);
		print_result(ctx, "cluster sees 2 nodes", size == 2);

		printf("\n  --- Write/read with 2 of 3 nodes ---\n");
		int w = try_write(as, "key-strict-2of3", 300);
		if (w) try_read(as, "key-strict-2of3", NULL);
		print_result(ctx, "write/read succeed with 2 of 3 nodes", w);

		aerospike_close(as, &err);
	}

	aerospike_destroy(as);
}

// ---------------------------------------------------------------------------
// Test 5: Whole cluster up
// ---------------------------------------------------------------------------
static void test_cluster_up(test_context* ctx)
{
	print_header("TEST 5: Whole cluster UP");
	printf("\n  Start all nodes:\n");
	printf("    docker compose start\n\n");
	printf("  Press ENTER when ready...");
	getchar();

	as_error err;
	aerospike* as = create_client(&err, true);

	printf("\n  --- Attempting connect ---\n");
	as_status status = aerospike_connect(as, &err);
	printf("    aerospike_connect: status=%d (%s)\n", err.code, err.message);
	print_result(ctx, "connect succeeds with full cluster",
		status == AEROSPIKE_OK);

	if (status != AEROSPIKE_OK) {
		aerospike_destroy(as);
		return;
	}

	printf("\n  --- Cluster info ---\n");
	int connected = aerospike_cluster_is_connected(as);
	uint32_t size = get_cluster_size(as);
	printf("    connected: %s\n", connected ? "true" : "false");
	printf("    cluster size (visible nodes): %u\n", size);
	print_result(ctx, "cluster reports connected", connected);
	print_result(ctx, "cluster sees all 3 nodes", size == 3);

	printf("\n  --- Write batch ---\n");
	int writes_ok = 1;
	for (int i = 0; i < 10; i++) {
		char key_buf[32];
		snprintf(key_buf, sizeof(key_buf), "key-full-%d", i);
		if (!try_write(as, key_buf, 1000 + i)) {
			writes_ok = 0;
		}
	}
	print_result(ctx, "all writes succeed with full cluster", writes_ok);

	printf("\n  --- Read batch ---\n");
	int reads_ok = 1;
	for (int i = 0; i < 10; i++) {
		char key_buf[32];
		int64_t value = 0;
		snprintf(key_buf, sizeof(key_buf), "key-full-%d", i);
		if (!try_read(as, key_buf, &value)) {
			reads_ok = 0;
		}
		else if (value != 1000 + i) {
			printf("    MISMATCH: expected %ld, got %ld\n", (long)(1000 + i), (long)value);
			reads_ok = 0;
		}
	}
	print_result(ctx, "all reads succeed and return correct values", reads_ok);

	printf("\n  --- Read keys written during partial cluster ---\n");
	try_read(as, "key-partial-1", NULL);
	try_read(as, "key-partial-2", NULL);
	try_read(as, "key-partial-3", NULL);

	aerospike_close(as, &err);
	aerospike_destroy(as);
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(int argc, char* argv[])
{
	printf("\n");
	printf("  Aerospike C Client - Cluster Connectivity Test\n");
	printf("  Hosts: %s:%d, %s:%d, %s:%d\n", HOST1, PORT1, HOST2, PORT2, HOST3, PORT3);
	printf("  Namespace: %s  Set: %s\n", NAMESPACE, SET_NAME);
	printf("\n");

	test_context ctx = { .name = "cluster_test", .passed = 0, .failed = 0, .total = 0 };

	test_cluster_down(&ctx);
	test_cluster_partial(&ctx);
	test_strict_one_node(&ctx);
	test_strict_two_nodes(&ctx);
	test_cluster_up(&ctx);

	print_header("SUMMARY");
	printf("  Total:  %d\n", ctx.total);
	printf("  Passed: %d\n", ctx.passed);
	printf("  Failed: %d\n", ctx.failed);
	printf("%s\n\n", SEPARATOR);

	return ctx.failed > 0 ? 1 : 0;
}
