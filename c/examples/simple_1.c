/*****************************************************************************/
// Copyright (c) 2020-2025 Yuji KOGUMA
// Released under the MIT license
// https://opensource.org/licenses/mit-license.php
/*****************************************************************************/
/*
 * C-binding port of example/simple_1.cpp.
 *
 * This program solves the following simple linear integer optimization
 * problem:
 *   (P):  minimize       x_1 + 10 x_2
 *            x
 *        subject to   66 x_1 + 14 x_2 >= 1430,
 *                    -82 x_1 + 28 x_2 >= 1306,
 *                        x_1 and x_2 are integer.
 *
 * The optimal solution is (x_1, x_2) = (7, 70) with objective value 707.
 */
#include <stdio.h>
#include <stdlib.h>

#include "printemps_c.h"

/* Abort with the library's error message if `status` indicates failure. */
static void check(printemps_status_t status, const char *context) {
    if (status != PRINTEMPS_OK) {
        fprintf(stderr, "error during %s: %s\n", context,
                printemps_last_error_message());
        exit(EXIT_FAILURE);
    }
}

int main(void) {
    printemps_model_t          *model = NULL;
    printemps_variable_proxy_t *x     = NULL;
    printemps_constraint_proxy_t *g   = NULL;

    check(printemps_model_create(&model), "model_create");

    /* x = model.create_variables("x", 2, -100, 100); */
    check(printemps_model_create_variables(model, "x", 2, -100, 100, &x),
          "create_variables");

    /* g = model.create_constraints("g", 2); */
    check(printemps_model_create_constraints(model, "g", 2, &g),
          "create_constraints");

    /* g(0) = 66 x_1 + 14 x_2 >= 1430 */
    {
        printemps_linear_expr_t *e = NULL;
        check(printemps_linear_expr_create(&e), "linear_expr_create");
        check(printemps_linear_expr_add_term(e, x, 0, 66.0), "add_term");
        check(printemps_linear_expr_add_term(e, x, 1, 14.0), "add_term");
        check(printemps_constraint_proxy_set(g, 0, e,
                                             PRINTEMPS_CONSTRAINT_GREATER,
                                             1430.0),
              "constraint_proxy_set");
        check(printemps_linear_expr_free(e), "linear_expr_free");
    }

    /* g(1) = -82 x_1 + 28 x_2 >= 1306 */
    {
        printemps_linear_expr_t *e = NULL;
        check(printemps_linear_expr_create(&e), "linear_expr_create");
        check(printemps_linear_expr_add_term(e, x, 0, -82.0), "add_term");
        check(printemps_linear_expr_add_term(e, x, 1, 28.0), "add_term");
        check(printemps_constraint_proxy_set(g, 1, e,
                                             PRINTEMPS_CONSTRAINT_GREATER,
                                             1306.0),
              "constraint_proxy_set");
        check(printemps_linear_expr_free(e), "linear_expr_free");
    }

    /* model.minimize(x_1 + 10 x_2); */
    {
        printemps_linear_expr_t *obj = NULL;
        check(printemps_linear_expr_create(&obj), "linear_expr_create");
        check(printemps_linear_expr_add_term(obj, x, 0, 1.0), "add_term");
        check(printemps_linear_expr_add_term(obj, x, 1, 10.0), "add_term");
        check(printemps_model_minimize(model, obj), "minimize");
        check(printemps_linear_expr_free(obj), "linear_expr_free");
    }

    /* result = solve(&model); */
    printemps_result_t *result = NULL;
    check(printemps_solve(model, NULL, &result), "solve");

    double objective = 0.0;
    check(printemps_result_objective(result, &objective), "objective");

    printemps_int_value_proxy_t *xv = NULL;
    check(printemps_result_variables(result, "x", &xv), "variables");
    int x0 = 0;
    int x1 = 0;
    check(printemps_int_value_proxy_value(xv, 0, &x0), "x(0)");
    check(printemps_int_value_proxy_value(xv, 1, &x1), "x(1)");

    printf("objective = %g\n", objective);
    printf("x(0) = %d\n", x0);
    printf("x(1) = %d\n", x1);

    check(printemps_result_free(result), "result_free");
    check(printemps_model_free(model), "model_free");

    return 0;
}
