/*****************************************************************************/
// Copyright (c) 2020-2025 Yuji KOGUMA
// Released under the MIT license
// https://opensource.org/licenses/mit-license.php
/*****************************************************************************/
/*
 * C-binding port of example/knapsack.cpp.
 *
 * Maximizes the total price of items put into a knapsack subject to weight and
 * volume capacities:
 *
 *   (P):  maximize  sum_n p_n x_n
 *            x
 *        subject to sum_n w_n x_n <= C_w,
 *                   sum_n v_n x_n <= C_v,
 *                   x_n in {0, 1}.
 *
 * It exercises 1-D binary variables, the dot-product expression builder, and
 * solver options.
 */
#include <stdio.h>
#include <stdlib.h>

#include "printemps_c.h"

static void check(printemps_status_t status, const char *context) {
    if (status != PRINTEMPS_OK) {
        fprintf(stderr, "error during %s: %s\n", context,
                printemps_last_error_message());
        exit(EXIT_FAILURE);
    }
}

int main(void) {
    const int number_of_items = 10000;
    const int weight_capacity = 30000;
    const int volume_capacity = 30000;

    double *weights = malloc((size_t)number_of_items * sizeof(double));
    double *volumes = malloc((size_t)number_of_items * sizeof(double));
    double *prices  = malloc((size_t)number_of_items * sizeof(double));
    if (!weights || !volumes || !prices) {
        fprintf(stderr, "allocation failed\n");
        return EXIT_FAILURE;
    }

    for (int n = 0; n < number_of_items; n++) {
        int price  = rand() % 100;
        prices[n]  = price;
        weights[n] = price + rand() % 10;
        volumes[n] = price + rand() % 10;
    }

    printemps_model_t          *model = NULL;
    printemps_variable_proxy_t *x     = NULL;
    check(printemps_model_create(&model), "model_create");

    /* x = model.create_variables("x", number_of_items, 0, 1); */
    check(printemps_model_create_variables(model, "x", number_of_items, 0, 1,
                                           &x),
          "create_variables");

    /* total_weight = x.dot(weights), as a named expression. */
    {
        printemps_expression_proxy_t *expr_proxy = NULL;
        printemps_linear_expr_t      *e          = NULL;
        check(printemps_model_create_expression(model, "total_weight",
                                                &expr_proxy),
              "create_expression");
        check(printemps_linear_expr_create(&e), "linear_expr_create");
        check(printemps_linear_expr_add_dot(e, x, weights, number_of_items),
              "add_dot");
        check(printemps_expression_proxy_set(expr_proxy, 0, e),
              "expression_proxy_set");
        check(printemps_linear_expr_free(e), "linear_expr_free");
    }

    /* Constraint: sum_n w_n x_n <= C_w */
    {
        printemps_constraint_proxy_t *c = NULL;
        printemps_linear_expr_t      *e = NULL;
        check(printemps_model_create_constraint(model, "weight", &c),
              "create_constraint");
        check(printemps_linear_expr_create(&e), "linear_expr_create");
        check(printemps_linear_expr_add_dot(e, x, weights, number_of_items),
              "add_dot");
        check(printemps_constraint_proxy_set(c, 0, e, PRINTEMPS_CONSTRAINT_LESS,
                                             weight_capacity),
              "constraint_proxy_set");
        check(printemps_linear_expr_free(e), "linear_expr_free");
    }

    /* Constraint: sum_n v_n x_n <= C_v */
    {
        printemps_constraint_proxy_t *c = NULL;
        printemps_linear_expr_t      *e = NULL;
        check(printemps_model_create_constraint(model, "volume", &c),
              "create_constraint");
        check(printemps_linear_expr_create(&e), "linear_expr_create");
        check(printemps_linear_expr_add_dot(e, x, volumes, number_of_items),
              "add_dot");
        check(printemps_constraint_proxy_set(c, 0, e, PRINTEMPS_CONSTRAINT_LESS,
                                             volume_capacity),
              "constraint_proxy_set");
        check(printemps_linear_expr_free(e), "linear_expr_free");
    }

    /* model.maximize(x.dot(prices)); */
    {
        printemps_linear_expr_t *obj = NULL;
        check(printemps_linear_expr_create(&obj), "linear_expr_create");
        check(printemps_linear_expr_add_dot(obj, x, prices, number_of_items),
              "add_dot");
        check(printemps_model_maximize(model, obj), "maximize");
        check(printemps_linear_expr_free(obj), "linear_expr_free");
    }

    /* Solve with a verbose option. */
    printemps_option_t *option = NULL;
    check(printemps_option_create(&option), "option_create");
    check(printemps_option_set_verbose(option, PRINTEMPS_VERBOSE_OUTER),
          "set_verbose");

    printemps_result_t *result = NULL;
    check(printemps_solve(model, option, &result), "solve");

    double objective       = 0.0;
    int    is_feasible     = 0;
    double total_violation = 0.0;
    check(printemps_result_objective(result, &objective), "objective");
    check(printemps_result_is_feasible(result, &is_feasible), "is_feasible");
    check(printemps_result_total_violation(result, &total_violation),
          "total_violation");

    printf("objective       = %g\n", objective);
    printf("is_feasible     = %s\n", is_feasible ? "true" : "false");
    printf("total_violation = %g\n", total_violation);

    check(printemps_result_free(result), "result_free");
    check(printemps_option_free(option), "option_free");
    check(printemps_model_free(model), "model_free");

    free(weights);
    free(volumes);
    free(prices);
    return 0;
}
