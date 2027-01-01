//== line: 					for (i = 0; i < k_short_list_count + k_long_list_count; i++)      // long_results are right after results
					// Each list by itself. The original takes both for one, but a compiler of today may count on an index to stay inside of its list
					for (i = 0; i < k_long_list_count; i++)
						if (FAILED(task->ticket->long_results[i]))
							incomplete = 1;
					for (i = 0; i < k_short_list_count; i++)
