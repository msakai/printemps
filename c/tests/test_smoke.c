/*****************************************************************************/
// Copyright (c) 2020-2025 Yuji KOGUMA
// Released under the MIT license
// https://opensource.org/licenses/mit-license.php
/*****************************************************************************/
/*
 * Minimal smoke test for the printemps C binding. It rebuilds the simple_1
 * model and asserts the known optimal solution (x_1, x_2) = (7, 70) with
 * objective value 707, exercising the full create -> solve -> read path
 * through the C ABI.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "printemps_c.h"

static int failures = 0;

#define CHECK_OK(call)                                                    \
    do {                                                                  \
        printemps_status_t _s = (call);                                   \
        if (_s != PRINTEMPS_OK) {                                         \
            fprintf(stderr, "FAIL: %s -> status %d: %s\n", #call, _s,     \
                    printemps_last_error_message());                      \
            failures++;                                                   \
        }                                                                 \
    } while (0)

#define EXPECT(cond)                                              \
    do {                                                          \
        if (!(cond)) {                                            \
            fprintf(stderr, "FAIL: expectation \"%s\"\n", #cond); \
            failures++;                                           \
        }                                                         \
    } while (0)

int main(void) {
    /* The version string should be non-empty. */
    EXPECT(printemps_version() != NULL && strlen(printemps_version()) > 0);

    printemps_model_t            *model = NULL;
    printemps_variable_proxy_t   *x     = NULL;
    printemps_constraint_proxy_t *g     = NULL;

    CHECK_OK(printemps_model_create(&model));
    CHECK_OK(printemps_model_create_variables(model, "x", 2, -100, 100, &x));
    CHECK_OK(printemps_model_create_constraints(model, "g", 2, &g));

    int count = 0;
    CHECK_OK(printemps_variable_proxy_num_elements(x, &count));
    EXPECT(count == 2);

    printemps_linear_expr_t *e0 = NULL;
    CHECK_OK(printemps_linear_expr_create(&e0));
    CHECK_OK(printemps_linear_expr_add_term(e0, x, 0, 66.0));
    CHECK_OK(printemps_linear_expr_add_term(e0, x, 1, 14.0));
    CHECK_OK(printemps_constraint_proxy_set(g, 0, e0,
                                            PRINTEMPS_CONSTRAINT_GREATER,
                                            1430.0));
    CHECK_OK(printemps_linear_expr_free(e0));

    printemps_linear_expr_t *e1 = NULL;
    CHECK_OK(printemps_linear_expr_create(&e1));
    CHECK_OK(printemps_linear_expr_add_term(e1, x, 0, -82.0));
    CHECK_OK(printemps_linear_expr_add_term(e1, x, 1, 28.0));
    CHECK_OK(printemps_constraint_proxy_set(g, 1, e1,
                                            PRINTEMPS_CONSTRAINT_GREATER,
                                            1306.0));
    CHECK_OK(printemps_linear_expr_free(e1));

    printemps_linear_expr_t *obj = NULL;
    CHECK_OK(printemps_linear_expr_create(&obj));
    CHECK_OK(printemps_linear_expr_add_term(obj, x, 0, 1.0));
    CHECK_OK(printemps_linear_expr_add_term(obj, x, 1, 10.0));
    CHECK_OK(printemps_model_minimize(model, obj));
    CHECK_OK(printemps_linear_expr_free(obj));

    /* Use a fixed seed for reproducibility. */
    printemps_option_t *option = NULL;
    CHECK_OK(printemps_option_create(&option));
    CHECK_OK(printemps_option_set_verbose(option, PRINTEMPS_VERBOSE_OFF));
    CHECK_OK(printemps_option_set_seed(option, 0));

    printemps_result_t *result = NULL;
    CHECK_OK(printemps_solve(model, option, &result));

    int is_feasible = 0;
    CHECK_OK(printemps_result_is_feasible(result, &is_feasible));
    EXPECT(is_feasible == 1);

    double objective = 0.0;
    CHECK_OK(printemps_result_objective(result, &objective));
    EXPECT(fabs(objective - 707.0) < 1e-6);

    printemps_int_value_proxy_t *xv = NULL;
    CHECK_OK(printemps_result_variables(result, "x", &xv));
    int x0 = 0;
    int x1 = 0;
    CHECK_OK(printemps_int_value_proxy_value(xv, 0, &x0));
    CHECK_OK(printemps_int_value_proxy_value(xv, 1, &x1));
    EXPECT(x0 == 7);
    EXPECT(x1 == 70);

    /* Error path: looking up a non-existent variable group should fail and
     * leave a message, not crash. */
    printemps_int_value_proxy_t *missing = NULL;
    printemps_status_t bad = printemps_result_variables(result, "nope", &missing);
    EXPECT(bad != PRINTEMPS_OK);
    EXPECT(strlen(printemps_last_error_message()) > 0);

    CHECK_OK(printemps_result_free(result));
    CHECK_OK(printemps_option_free(option));
    CHECK_OK(printemps_model_free(model));

    if (failures == 0) {
        printf("all checks passed\n");
        return 0;
    }
    fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
}
