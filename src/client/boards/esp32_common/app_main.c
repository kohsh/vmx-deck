/**
 * @file app_main.c
 * @brief ESP-IDF's entry point for the deck's app: ESP-IDF has started the
 *        scheduler and calls app_main() from its main task, which runs the
 *        portable main() (src/client/main.c). Its embrOsStartScheduler()
 *        ends this task once the deck's tasks are made.
 */

/* ==== Public Function Declarations ======================================== */

int  main(void);
void app_main(void);

/* ==== Public Function Implementations ===================================== */

void
app_main
(
    void
)
{
    (void)main();
}
